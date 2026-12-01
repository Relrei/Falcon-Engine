/* SPDX-FileCopyrightText: 2026 Falcon
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "scene/falcon_cluster_lod.h"

#include "scene/attribute.h"
#include "scene/camera.h"
#include "scene/devicescene.h"
#include "scene/film.h"
#include "scene/integrator.h"
#include "scene/mesh.h"
#include "scene/object.h"
#include "scene/scene.h"

#include "util/hash.h"
#include "util/log.h"
#include "util/map.h"
#include "util/string.h"
#include "util/thread.h"
#include "util/time.h"
#include "util/transform.h"
#include "util/vector.h"

#ifdef WITH_FALCON_CLUSTER_LOD
#  include "vg_format.h"
#endif

#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <memory>
#include <thread>
#include <unordered_map>

CCL_NAMESPACE_BEGIN

namespace {
thread_mutex falcon_cluster_settings_mutex;
FalconClusterSettings falcon_cluster_settings;
}  // namespace

void FalconClusterLod::set_settings(const FalconClusterSettings &settings)
{
  const thread_scoped_lock lock(falcon_cluster_settings_mutex);
  falcon_cluster_settings = settings;
}

FalconClusterSettings FalconClusterLod::get_settings()
{
  const thread_scoped_lock lock(falcon_cluster_settings_mutex);
  return falcon_cluster_settings;
}

#ifdef WITH_FALCON_CLUSTER_LOD

namespace {

/* Triangle limit: the allowed error is tried at pixels * 2^(k / 4), k = 0 .. kBudgetSteps - 1
 * (up to 16384 times), and the finest that fits is taken. */
constexpr int kBudgetSteps = 57;
float budget_step_scale(const int k)
{
  return exp2f(float(k) * 0.25f);
}

/* An environment variable when set (the test scripts), else the panel's value. */
const char *env_set(const char *name)
{
  const char *e = getenv(name);
  return (e && *e) ? e : nullptr;
}

/* Meshes with fewer triangles than this are left alone (a tree of one or two clusters). */
constexpr size_t kMinTriangles = 512;

/* Bumped when the input given to vg_build or the meaning of the tree changes, so trees saved on
 * disk by an older build are not used. */
constexpr uint64_t kTreeVersion = 3;

/* Default weight of the shading normal error, relative to the size of the merged group
 * (vg::BuildOptions::normal_weight_relative). With vg_build's old fixed 0.02 world units per unit
 * of normal difference, the 4 px cut of junkshop's scale (Weigth, smooth metal) bent the
 * reflections of its rim (2026-11-12). */
constexpr float kDefaultNormalWeight = 0.5f;

/* Default largest size of the tree files on disk; the least recently used go first. */
constexpr uint64_t kDefaultCacheMaxSize = uint64_t(4) << 30;

uint64_t hash_bytes(const void *data, const size_t n, uint64_t h = 1469598103934665603ull)
{
  const unsigned char *p = static_cast<const unsigned char *>(data);
  for (size_t i = 0; i < n; i++) {
    h = (h ^ p[i]) * 1099511628211ull;
  }
  return h;
}

AttributeElement base_element(const AttributeElement e)
{
  return AttributeElement(e & ~(ATTR_ELEMENT_IS_NORMAL | ATTR_ELEMENT_IS_BYTE));
}

float3 read_float3(const Attribute *attr, const size_t i)
{
  const float *f = reinterpret_cast<const float *>(static_cast<const char *>(attr->data()) +
                                                   i * attr->data_sizeof());
  return make_float3(f[0], f[1], f[2]);
}

/* Normals are stored packed (octahedral, 4 bytes) when the element has ATTR_ELEMENT_IS_NORMAL.
 * (Before 2026-11-12 these were read as three floats, which gave vg_build garbage normals.) */
float3 read_normal(const Attribute *attr, const size_t i)
{
  if (attr->element & ATTR_ELEMENT_IS_NORMAL) {
    return attr->data<packed_normal>()[i].decode();
  }
  return read_float3(attr, i);
}

/* Trees built from the same split mesh are shared (repeated F12, linked duplicates). */
struct DagCache {
  thread_mutex mutex;
  std::unordered_map<uint64_t, std::shared_ptr<const vg::Dag>> dags;
  std::unordered_map<uint64_t, bool> used;
  /* Signature (triangles + vertex count) of the meshes this code has cut, so a mesh tagged
   * modified without being synced again is not cut twice. */
  std::unordered_map<const Mesh *, uint64_t> cut_signature;
  /* Which tree and cluster each triangle of a cut mesh came from, for writing the ray hits per
   * cluster (FALCON_CLUSTER_LOD_HEAT_OUT). */
  struct CutInfo {
    uint64_t key = 0;
    string name;
    vector<uint32_t> tri_cluster;
    /* FALCON_VIEW: per triangle, FALCON_VIEW_STRIDE numbers (see falcon_view_fill). */
    vector<float> view;
    /* Where the mesh's triangles start in the hit counts (set when the counts are allocated;
     * the meshes may be gone when the counts are read back). */
    size_t prim_offset = SIZE_MAX;
  };
  std::unordered_map<const Mesh *, CutInfo> cut_info;
  /* The scene that cut each mesh. Several sessions (viewports) share this cache, and each only
   * prunes its own meshes; pruning by "not in my scene" removed the other viewports' cuts
   * (2026-11-13: 3 of 4 viewports showed no clusters). Entries of a scene that is gone stay until
   * a later mesh takes the same address. */
  std::unordered_map<const Mesh *, const Scene *> cut_owner;

  /* FALCON_CLUSTER_LOD_LIVE: the mesh as synced, before its cut, to cut it again when the
   * viewport camera moves. Attributes are found again by standard or name, not kept as pointers
   * (attributes can be added and removed between updates). */
  struct Source {
    struct Attr {
      AttributeStandard std = ATTR_STD_NONE;
      ustring name;
      AttributeElement element = ATTR_ELEMENT_NONE;
      size_t size = 0;
      vector<char> bytes;
    };
    /* The tree, kept in memory while the mesh lives (end() would drop trees unused this update). */
    uint64_t key = 0;
    size_t num_verts = 0;
    array<int> triangles;
    array<int> shader;
    array<bool> smooth;
    vector<Attr> attrs;
  };
  std::unordered_map<const Mesh *, Source> sources;
  /* Camera of the last cut of each scene: position, field of view and image width. */
  struct CutCamera {
    float3 pos;
    float fov;
    int width;
    /* FALCON_CLUSTER_LOD_OFFSCREEN: the cut used ray hits (else the next stop cuts again with
     * the hits counted meanwhile). */
    bool with_hits;
  };
  std::unordered_map<const Scene *, CutCamera> cut_camera;
  /* FALCON_SURFACE_CACHE: 1 for each triangle of the cut at the coarsest level. */
  std::unordered_map<const Mesh *, vector<uint8_t>> coarse;
  /* Scenes whose next update cuts their meshes again (set by live_tag_recut). */
  std::unordered_map<const Scene *, bool> recut_pending;
};

DagCache &dag_cache()
{
  static DagCache cache;
  return cache;
}

const char *heat_out_path()
{
  const char *lod = getenv("FALCON_CLUSTER_LOD");
  const char *out = getenv("FALCON_CLUSTER_LOD_HEAT_OUT");
  return (lod && atof(lod) > 0.0 && out && *out) ? out : nullptr;
}

/* Ray hits of each cluster, by tree key (FALCON_CLUSTER_LOD_HEAT_IN): seen directly or through
 * perfect mirrors and glass, the others (weighted), blocking shadow rays (weighted), from the
 * lights (weighted), where caustics land, and the caustic paths that bounced off the cluster and
 * then landed where the camera sees (2026-11-13). Lines
 * "<cluster> <direct> <other> <shadow> <light> <caustic> <caster>"; files with fewer numbers
 * per cluster lack the last ones, and a single number counts as other. "pixels N" is the image size of the
 * first render; hits are scaled by the pixels of this render over it, so the first render can be
 * smaller. "light_samples N" is the samples that started from the lights. */
struct HeatHits {
  float direct = 0.0f, other = 0.0f, shadow = 0.0f, light = 0.0f, caustic = 0.0f;
  float caster = 0.0f;
};
struct HeatFile {
  std::unordered_map<uint64_t, std::unordered_map<uint32_t, HeatHits>> trees;
  int samples = 0;
  int light_samples = 0;
  double pixels = 0.0;
};

/* FALCON_CLUSTER_LOD_OFFSCREEN with FALCON_CLUSTER_LOD_LIVE: the hits each viewport counted
 * since its camera stopped, for its next cut (guarded by the DagCache mutex). */
std::unordered_map<const Scene *, HeatFile> &live_heat()
{
  static std::unordered_map<const Scene *, HeatFile> heat;
  return heat;
}

bool offscreen_enabled()
{
  static const bool on = [] {
    const char *e = getenv("FALCON_CLUSTER_LOD_OFFSCREEN");
    return e && atoi(e) != 0;
  }();
  return on;
}

bool read_heat(const string &path, HeatFile &heat)
{
  std::ifstream f(path);
  if (!f) {
    return false;
  }
  string line;
  std::unordered_map<uint32_t, HeatHits> *tree = nullptr;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    string word;
    ls >> word;
    if (word == "samples") {
      ls >> heat.samples;
    }
    else if (word == "pixels") {
      ls >> heat.pixels;
    }
    else if (word == "light_samples") {
      ls >> heat.light_samples;
    }
    else if (word == "mesh") {
      string key_hex;
      ls >> key_hex;
      tree = &heat.trees[std::strtoull(key_hex.c_str(), nullptr, 16)];
    }
    else if (tree) {
      const uint32_t cluster = uint32_t(std::strtoul(word.c_str(), nullptr, 10));
      float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f, e = 0.0f, g = 0.0f;
      ls >> a;
      HeatHits &hits = (*tree)[cluster];
      if (ls >> b) {
        hits.direct += a;
        hits.other += b;
        if (ls >> c) {
          hits.shadow += c;
          if (ls >> d) {
            hits.light += d;
            if (ls >> e) {
              hits.caustic += e;
              if (ls >> g) {
                hits.caster += g;
              }
            }
          }
        }
      }
      else {
        hits.other += a;
      }
    }
  }
  return heat.samples > 0;
}

uint64_t mesh_signature(Mesh *mesh)
{
  const array<int> &tris = mesh->get_triangles();
  const uint64_t nv = mesh->num_verts();
  return hash_bytes(tris.data(), tris.size() * sizeof(int), hash_bytes(&nv, sizeof(nv)));
}

/* A tree read from disk belongs to a split mesh of `num_split` vertices (the key is a 64-bit hash,
 * so check what the cut relies on). */
bool tree_fits(const vg::Dag &dag, const size_t num_split)
{
  const size_t nv = dag.positions.size() / 3;
  if (dag.attrs.inst.size() != nv || dag.normals.size() != nv * 3 || dag.clusters.empty()) {
    return false;
  }
  for (const uint32_t s : dag.attrs.inst) {
    if (s >= num_split) {
      return false;
    }
  }
  for (const uint32_t i : dag.indices) {
    if (i >= nv) {
      return false;
    }
  }
  for (const vg::Cluster &cl : dag.clusters) {
    if (size_t(cl.index_offset) + size_t(cl.triangle_count) * 3 > dag.indices.size()) {
      return false;
    }
  }
  return true;
}

/* Keep the tree files under `max_size` bytes, dropping the least recently used. */
void prune_disk_cache(const string &dir, const uint64_t max_size)
{
  namespace fs = std::filesystem;
  struct Entry {
    fs::path path;
    fs::file_time_type time;
    uint64_t size;
  };
  vector<Entry> entries;
  uint64_t total = 0;
  std::error_code ec;
  for (const fs::directory_entry &e : fs::directory_iterator(dir, ec)) {
    if (e.path().extension() != ".vdag") {
      continue;
    }
    std::error_code ec2;
    const uint64_t size = e.file_size(ec2);
    const fs::file_time_type time = e.last_write_time(ec2);
    if (!ec2) {
      entries.push_back({e.path(), time, size});
      total += size;
    }
  }
  if (total <= max_size) {
    return;
  }
  std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
    return a.time < b.time;
  });
  size_t removed = 0;
  for (const Entry &e : entries) {
    if (total <= max_size) {
      break;
    }
    std::error_code ec2;
    if (fs::remove(e.path, ec2)) {
      total -= e.size;
      removed++;
    }
  }
  LOG_INFO << "Falcon cluster LOD: tree cache over its limit, removed " << removed
           << " old trees";
}

}  // namespace

static std::map<uint64_t, string> gather_heat(Scene *scene,
                                              HeatFile &out,
                                              int samples,
                                              int light_samples);

struct FalconClusterLodState {
  Scene *scene = nullptr;
  float pixels = 1.0f;

  /* How the trees are built (part of the tree's key). */
  vg::BuildOptions options;
  uint64_t options_hash = 0;

  /* Directory for tree files, empty when off. */
  string cache_dir;
  uint64_t cache_max_size = kDefaultCacheMaxSize;

  /* Size of one pixel in world units at distance d: d * pixel_angle (perspective, panorama) or
   * ortho_size (orthographic). */
  bool ortho = false;
  float3 cam_pos = zero_float3();
  float pixel_angle = 0.0f;
  float ortho_size = 0.0f;
  float near_dist = 1e-3f;

  struct Instance {
    Transform tfm;
    float scale;
  };
  std::unordered_map<const Mesh *, vector<Instance>> instances;

  /* Cut by ray hits (FALCON_CLUSTER_LOD_HEAT_IN). */
  bool use_heat = false;
  HeatFile heat;
  int heat_levels = 5;
  float heat_scale = 1.0f;
  float heat_shadow_scale = 1.0f;
  float heat_light_scale = 1.0f;
  /* Pixels of this render over the pixels of the render that counted the hits. */
  float heat_pixel_ratio = 1.0f;
  /* Bounds of the allowed screen error (pixels) of the cut by ray hits: the most hit groups get
   * heat_fine, groups without hits heat_coarse, one halving per step between. In pixels, so the
   * same bounds give finer levels near the camera and coarser far away. */
  float heat_fine = 1.0f, heat_coarse = 32.0f;
  /* Distance limits in meters (2026-11-13, asked for in meters): FALCON_CLUSTER_LOD_NEAR_M=<m>
   * keeps everything nearer than this at the finest level; FALCON_CLUSTER_LOD_FAR_M=<m> lets
   * everything farther than this be as coarse as far_pixels (the no-hits bound) even when hit.
   * 0 = off. The distance is from the camera to the nearest point of the cluster's bound, in any
   * direction (objects off screen use the same rule). */
  float near_m = 0.0f, far_m = 0.0f;
  /* Clusters no camera ray reached, directly or through mirrors and glass, and that cast no
   * caustic landing where the camera sees (off screen, hidden behind others) are cut at their
   * coarsest level (2026-11-13, asked for:
   * "見えない部分と画面外はクラスターレベルを最大に、ガラスの光線の場合はアクティブに").
   * FALCON_CLUSTER_LOD_UNSEEN=0 turns it off. The clusters only shadow rays hit (shadow casters
   * out of view) are kept by default (2026-11-16: Lone Monk's paving lost the shape of the shadow
   * of a roof out of view, relMSE 0.29 against 0.015 by the camera rule; 本人「崩れないこと」);
   * FALCON_CLUSTER_LOD_UNSEEN_SHADOW=0 cuts them coarsest as before. Needs the hit file. */
  bool unseen_coarsest = true;
  bool unseen_keep_shadow = true;
  size_t unseen_tris = 0;
  /* Off screen at the coarsest level (FALCON_CLUSTER_LOD_OFFSCREEN=1, 2026-11-16 本人「カメラ内は
   * 活性化かつカメラの距離に応じてLODを調整、LOD外はレベルを最大にして低ポリに」「ガラスの反射先は
   * 前の通り活性化を行う形、画面外でも同様に」): groups whose error sphere is inside the view
   * (widened by FALCON_CLUSTER_LOD_OFFSCREEN_MARGIN, default 0.1 of the half size on each side)
   * use the camera rule; groups outside it are cut at their coarsest level unless ray hits show
   * them seen through mirrors or glass, casting a seen caustic, or casting shadows (those keep the
   * camera rule, off screen too). The hits come from FALCON_CLUSTER_LOD_HEAT_IN (a prepass) or,
   * in the viewport with FALCON_CLUSTER_LOD_LIVE, from the samples since the camera stopped.
   * Without hits for a mesh the camera rule is used everywhere (shadows of meshes out of view
   * broke when cut coarsest, Lone Monk 2026-11-16). */
  bool offscreen = false;
  bool has_hits = false;
  /* 0: no view test (panorama), 1: perspective (planes through the camera), 2: orthographic. */
  int view_kind = 0;
  Transform worldtocamera;
  float3 view_planes[4]; /* Inward normals in camera space (perspective). */
  float ortho_hx = 0.0f, ortho_hy = 0.0f;
  size_t offscreen_tris = 0, offscreen_nohits = 0;
  /* Allowed error of the clusters off screen that only shadow rays hit
   * (FALCON_CLUSTER_LOD_OFFSCREEN_SHADOW_PX, default 8; FALCON_CLUSTER_LOD_UNSEEN_SHADOW=0 cuts
   * them coarsest). */
  float offscreen_shadow_pixels = 8.0f;

  bool sphere_in_view(const vector<Instance> &insts, const vg::Sphere &s) const
  {
    if (view_kind == 0) {
      return true;
    }
    const float3 c = make_float3(s.center[0], s.center[1], s.center[2]);
    for (const Instance &inst : insts) {
      const float3 p = transform_point(&worldtocamera, transform_point(&inst.tfm, c));
      const float r = s.radius * inst.scale;
      if (view_kind == 2) {
        if (fabsf(p.x) <= ortho_hx + r && fabsf(p.y) <= ortho_hy + r && p.z >= -r) {
          return true;
        }
        continue;
      }
      if (p.z < -r) {
        continue;
      }
      bool inside = true;
      for (int i = 0; i < 4 && inside; i++) {
        inside = dot(view_planes[i], p) >= -r;
      }
      if (inside) {
        return true;
      }
    }
    return false;
  }

  /* Triangle limit (FalconClusterSettings::max_triangles): the triangles of each measured mesh
   * at each step of the allowed error, and the factor fit_budget() chose for the allowed error. */
  size_t max_triangles = 0;
  std::unordered_map<const Mesh *, vector<size_t>> budget_counts;
  float budget_scale = 1.0f;
  /* Settings from the panel (no FALCON_CLUSTER_LOD in the environment). */
  bool from_panel = false;

  /* FALCON_CLUSTER_LOD_LIVE: this update cuts the meshes again from their kept originals. */
  bool recut = false;
  size_t restored = 0;
  double restore_seconds = 0.0;
  float far_pixels = 32.0f;
  size_t heat_meshes = 0, heat_missing = 0;

  thread_mutex stats_mutex;
  /* Meshes the cut would not make smaller, kept whole, and their triangles. */
  size_t kept_whole = 0, kept_tris = 0;
  size_t meshes = 0, skipped_cut = 0, tris_in = 0, tris_out = 0, built = 0, reused = 0, loaded = 0,
         written = 0;
  double build_seconds = 0.0, load_seconds = 0.0, cut_seconds = 0.0;

  float pixel_size(const float dist) const
  {
    return ortho ? ortho_size : max(dist, near_dist) * pixel_angle;
  }

  /* Largest projected error of an error sphere over the instances of a mesh, in units of the
   * allowed error: pixels times w (1 / allowed pixels), with the meter limits applied. Over 1 means
   * too coarse. Stays monotonic for the cut: a parent's sphere holds its children's, so it is never
   * farther, and the limits only grow with nearness. */
  float projected(const vector<Instance> &insts,
                  const vg::Sphere &s,
                  const float error,
                  const float w) const
  {
    if (error <= 0.0f) {
      return 0.0f;
    }
    const float w_far = min(w, 1.0f / far_pixels);
    const float3 c = make_float3(s.center[0], s.center[1], s.center[2]);
    float result = 0.0f;
    for (const Instance &inst : insts) {
      const float3 cw = transform_point(&inst.tfm, c);
      const float dist = len(cw - cam_pos) - s.radius * inst.scale;
      if (dist < near_m) {
        return FLT_MAX;
      }
      const float wi = (far_m > 0.0f && dist > far_m) ? w_far : w;
      result = max(result, error * inst.scale / pixel_size(dist) * wi);
    }
    return result;
  }
};

FalconClusterLod::FalconClusterLod() : state(make_unique<FalconClusterLodState>()) {}
FalconClusterLod::~FalconClusterLod() = default;

unique_ptr<FalconClusterLod> FalconClusterLod::begin(Scene *scene)
{
  const FalconClusterSettings ui = get_settings();
  const char *env = getenv("FALCON_CLUSTER_LOD");
  const float pixels = env ? float(atof(env)) : (ui.enabled ? ui.pixels : 0.0f);
  if (!(pixels > 0.0f)) {
    return nullptr;
  }

  unique_ptr<FalconClusterLod> lod(new FalconClusterLod());
  FalconClusterLodState &st = *lod->state;
  st.scene = scene;
  st.pixels = pixels;
  st.from_panel = (env == nullptr);

  /* Tree options. FALCON_CLUSTER_LOD_NORMAL=<k> weighs the shading normal error by k times the
   * group size (0: vg_build's fixed weight). For comparing (2026-11-12):
   * FALCON_CLUSTER_LOD_AREA=0 turns off area preservation, FALCON_CLUSTER_LOD_DECIMATE=0 the
   * component decimation (both on by default in vg_build). */
  st.options.verbose = false;
  st.options.normal_weight_relative = st.from_panel ? max(ui.normal, 0.0f) : kDefaultNormalWeight;
  if (const char *e = getenv("FALCON_CLUSTER_LOD_NORMAL")) {
    st.options.normal_weight_relative = max(float(atof(e)), 0.0f);
  }
  if (const char *e = getenv("FALCON_CLUSTER_LOD_AREA")) {
    st.options.preserve_area = atoi(e) != 0;
  }
  if (const char *e = getenv("FALCON_CLUSTER_LOD_DECIMATE")) {
    st.options.decimate_components = atoi(e) != 0;
  }
  {
    const vg::BuildOptions &o = st.options;
    const float f[] = {o.normal_weight_relative, o.normal_weight, o.uv_weight, o.bounded_error,
                       o.min_reduction, o.max_area_scale, o.max_total_scale};
    const uint32_t u[] = {o.max_triangles, o.max_vertices, o.group_size, o.lock_border, o.prune,
                          o.decimate_components, o.preserve_area, o.error_max};
    st.options_hash = hash_bytes(&kTreeVersion, sizeof(kTreeVersion));
    st.options_hash = hash_bytes(f, sizeof(f), st.options_hash);
    st.options_hash = hash_bytes(u, sizeof(u), st.options_hash);
  }

  /* Trees saved on disk: FALCON_CLUSTER_LOD_CACHE=<dir> (0: off; default
   * $XDG_CACHE_HOME/falcon-cluster-lod or ~/.cache/falcon-cluster-lod),
   * FALCON_CLUSTER_LOD_CACHE_MAXSIZE=<bytes> (default 4 GiB). */
  const char *cache_env = getenv("FALCON_CLUSTER_LOD_CACHE");
  if (cache_env && *cache_env) {
    if (string(cache_env) != "0") {
      st.cache_dir = cache_env;
    }
  }
  else if (const char *xdg = getenv("XDG_CACHE_HOME"); xdg && *xdg) {
    st.cache_dir = string(xdg) + "/falcon-cluster-lod";
  }
  else if (const char *home = getenv("HOME"); home && *home) {
    st.cache_dir = string(home) + "/.cache/falcon-cluster-lod";
  }
  if (const char *e = getenv("FALCON_CLUSTER_LOD_CACHE_MAXSIZE")) {
    st.cache_max_size = uint64_t(std::strtoull(e, nullptr, 10));
  }
  if (!st.cache_dir.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(st.cache_dir, ec);
    if (ec) {
      LOG_WARNING << "Falcon cluster LOD: cannot use the tree cache " << st.cache_dir << ": "
                  << ec.message();
      st.cache_dir.clear();
    }
  }

  if (const char *e = getenv("FALCON_CLUSTER_LOD_HEAT_IN"); e && *e) {
    if (read_heat(e, st.heat)) {
      st.use_heat = true;
      /* FALCON_CLUSTER_LOD_HEAT_FINE=<px> (default FALCON_CLUSTER_LOD) and
       * FALCON_CLUSTER_LOD_HEAT_COARSE=<px> (default fine * 2^FALCON_CLUSTER_LOD_HEAT_LEVELS,
       * levels default 5). */
      if (const char *l = getenv("FALCON_CLUSTER_LOD_HEAT_LEVELS")) {
        st.heat_levels = clamp(atoi(l), 0, 16);
      }
      st.heat_fine = st.pixels;
      if (const char *e = getenv("FALCON_CLUSTER_LOD_HEAT_FINE")) {
        st.heat_fine = max(float(atof(e)), 1e-3f);
      }
      st.heat_coarse = ldexpf(st.heat_fine, st.heat_levels);
      if (const char *e = getenv("FALCON_CLUSTER_LOD_HEAT_COARSE")) {
        st.heat_coarse = max(float(atof(e)), st.heat_fine);
        st.heat_levels = clamp(int(lroundf(log2f(st.heat_coarse / st.heat_fine))), 0, 16);
      }
      if (const char *k = getenv("FALCON_CLUSTER_LOD_HEAT_SCALE")) {
        st.heat_scale = max(float(atof(k)), 0.0f);
      }
      if (const char *k = getenv("FALCON_CLUSTER_LOD_HEAT_SHADOW_SCALE")) {
        st.heat_shadow_scale = max(float(atof(k)), 0.0f);
      }
      if (const char *k = getenv("FALCON_CLUSTER_LOD_HEAT_LIGHT_SCALE")) {
        st.heat_light_scale = max(float(atof(k)), 0.0f);
      }
      const double pixels = double(max(scene->camera->get_full_width(), 1)) *
                            double(max(scene->camera->get_full_height(), 1));
      if (st.heat.pixels > 0.0) {
        st.heat_pixel_ratio = float(pixels / st.heat.pixels);
      }
      LOG_INFO << "Falcon cluster LOD: ray hits from " << e << " (" << st.heat.trees.size()
               << " trees, " << st.heat.samples << " samples, " << st.heat.pixels
               << " pixels, x" << st.heat_pixel_ratio << " for this image), " << st.heat_levels
               << " steps from " << st.heat_fine << " px (most hits) to " << st.heat_coarse
               << " px (no hits), hit scale " << st.heat_scale << ", shadow "
               << st.heat_shadow_scale << ", from lights " << st.heat_light_scale << " ("
               << st.heat.light_samples << " samples)";
    }
    else {
      LOG_WARNING << "Falcon cluster LOD: cannot read the ray hits " << e;
    }
  }

  Camera *cam = scene->camera;
  st.cam_pos = transform_get_column(&cam->cameratoworld, 3);
  st.near_dist = max(cam->get_nearclip(), 1e-4f);
  const int width = max(cam->get_full_width(), 1);
  const int height = max(cam->get_full_height(), 1);
  if (cam->get_camera_type() == CAMERA_ORTHOGRAPHIC) {
    st.ortho = true;
    st.ortho_size = min(len(cam->full_dx), len(cam->full_dy));
  }
  else if (cam->get_camera_type() == CAMERA_PANORAMA) {
    /* Equirectangular-like: the full turn over the width. */
    st.pixel_angle = M_2PI_F / float(width);
  }
  else {
    /* As Camera::world_to_raster_size: the angle of one pixel at the image center. */
    const float3 raster = make_float3(0.5f * width, 0.5f * height, 0.0f);
    const float3 Pcamera = transform_perspective(&cam->full_rastertocamera, raster);
    const float3 D = transform_direction(&cam->cameratoworld, Pcamera);
    const float3 dx = len_squared(cam->full_dx) < len_squared(cam->full_dy) ? cam->full_dx :
                                                                              cam->full_dy;
    st.pixel_angle = len(normalize(D + dx) - normalize(D));
  }

  st.offscreen = offscreen_enabled();
  if (st.offscreen) {
    float margin = 0.1f;
    if (const char *e = getenv("FALCON_CLUSTER_LOD_OFFSCREEN_MARGIN")) {
      margin = max(float(atof(e)), 0.0f);
    }
    st.worldtocamera = transform_inverse(cam->cameratoworld);
    if (const char *e = getenv("FALCON_CLUSTER_LOD_OFFSCREEN_SHADOW_PX")) {
      st.offscreen_shadow_pixels = max(float(atof(e)), 1e-3f);
    }
    if (cam->get_camera_type() == CAMERA_ORTHOGRAPHIC) {
      st.view_kind = 2;
      const float3 a = transform_perspective(&cam->full_rastertocamera, zero_float3());
      const float3 b = transform_perspective(&cam->full_rastertocamera,
                                       make_float3(float(width), float(height), 0.0f));
      st.ortho_hx = 0.5f * fabsf(b.x - a.x) * (1.0f + margin);
      st.ortho_hy = 0.5f * fabsf(b.y - a.y) * (1.0f + margin);
    }
    else if (cam->get_camera_type() == CAMERA_PERSPECTIVE) {
      st.view_kind = 1;
      /* Corner directions, widened about the image center, in order around the image. */
      const float3 center = transform_perspective(
          &cam->full_rastertocamera, make_float3(0.5f * width, 0.5f * height, 0.0f));
      const float2 corners[4] = {make_float2(0.0f, 0.0f),
                                 make_float2(float(width), 0.0f),
                                 make_float2(float(width), float(height)),
                                 make_float2(0.0f, float(height))};
      float3 d[4];
      for (int i = 0; i < 4; i++) {
        const float3 p = transform_perspective(
            &cam->full_rastertocamera, make_float3(corners[i].x, corners[i].y, 0.0f));
        const float3 q = p / max(p.z, 1e-6f);
        const float3 c = center / max(center.z, 1e-6f);
        d[i] = make_float3(c.x + (q.x - c.x) * (1.0f + margin),
                           c.y + (q.y - c.y) * (1.0f + margin),
                           1.0f);
      }
      /* Inward normals: the side of each plane holding the center direction. */
      const float3 cdir = make_float3(center.x, center.y, max(center.z, 1e-6f));
      for (int i = 0; i < 4; i++) {
        float3 n = normalize(cross(d[i], d[(i + 1) % 4]));
        if (dot(n, cdir) < 0.0f) {
          n = -n;
        }
        st.view_planes[i] = n;
      }
    }
    else {
      st.view_kind = 0;
    }
  }

  for (Object *ob : scene->objects) {
    Geometry *geom = ob->get_geometry();
    if (!geom || !geom->is_mesh()) {
      continue;
    }
    FalconClusterLodState::Instance inst;
    inst.tfm = geom->transform_applied ? transform_identity() : ob->get_tfm();
    inst.scale = max(max(len(transform_get_column(&inst.tfm, 0)),
                         len(transform_get_column(&inst.tfm, 1))),
                     len(transform_get_column(&inst.tfm, 2)));
    st.instances[static_cast<const Mesh *>(geom)].push_back(inst);
  }

  {
    DagCache &cache = dag_cache();
    const thread_scoped_lock lock(cache.mutex);
    cache.used.clear();
    st.recut = cache.recut_pending.erase(scene) > 0;
    /* Off screen: the hits come from the prepass file, else from this viewport's samples. */
    if (st.offscreen) {
      if (st.use_heat) {
        st.use_heat = false;
        st.has_hits = true;
      }
      else {
        const auto it = live_heat().find(scene);
        if (it != live_heat().end() && it->second.samples > 0) {
          st.heat = it->second;
          st.has_hits = true;
        }
      }
      LOG_INFO << "Falcon cluster LOD: off screen at the coarsest level, view test "
               << (st.view_kind == 1 ? "perspective" : st.view_kind == 2 ? "orthographic" : "none")
               << ", hits " << (st.has_hits ? std::to_string(st.heat.trees.size()) + " trees, " +
                                                   std::to_string(st.heat.samples) + " samples" :
                                               string("none (camera rule everywhere)"));
    }
  }

  if (st.from_panel) {
    st.near_m = max(ui.near_m, 0.0f);
    st.far_m = max(ui.far_m, 0.0f);
    st.max_triangles = size_t(max(ui.max_triangles, 0));
  }
  if (const char *e = env_set("FALCON_CLUSTER_LOD_NEAR_M")) {
    st.near_m = max(float(atof(e)), 0.0f);
  }
  if (const char *e = env_set("FALCON_CLUSTER_LOD_FAR_M")) {
    st.far_m = max(float(atof(e)), 0.0f);
  }
  if (const char *e = env_set("FALCON_CLUSTER_LOD_MAX_TRIANGLES")) {
    st.max_triangles = size_t(std::strtoull(e, nullptr, 10));
  }
  st.far_pixels = st.use_heat     ? st.heat_coarse :
                  st.from_panel   ? max(ui.far_pixels, st.pixels) :
                                    max(st.pixels, 32.0f);
  if (const char *e = getenv("FALCON_CLUSTER_LOD_FAR_PX")) {
    st.far_pixels = max(float(atof(e)), 1e-3f);
  }
  if (const char *e = getenv("FALCON_CLUSTER_LOD_UNSEEN")) {
    st.unseen_coarsest = atoi(e) != 0;
  }
  if (const char *e = getenv("FALCON_CLUSTER_LOD_UNSEEN_SHADOW")) {
    st.unseen_keep_shadow = atoi(e) != 0;
  }
  if (st.near_m > 0.0f || st.far_m > 0.0f) {
    LOG_INFO << "Falcon cluster LOD: finest nearer than " << st.near_m << " m, up to "
             << st.far_pixels << " px farther than " << st.far_m << " m (0 = off)";
  }

  LOG_INFO << "Falcon cluster LOD: on (" << (st.from_panel ? "panel" : "environment") << "), "
           << st.pixels << " px"
           << (st.max_triangles ? ", at most " + std::to_string(st.max_triangles) + " triangles" :
                                  string())
           << (st.ortho ? " (orthographic)" : "") << ", pixel angle " << st.pixel_angle
           << ", normal weight " << st.options.normal_weight_relative << ", tree cache "
           << (st.cache_dir.empty() ? string("off") : st.cache_dir);
  return lod;
}

/* FALCON_CLUSTER_LOD_LIVE: put back the mesh as it was synced. Attributes added after the cut
 * (tangents, generated coordinates) have no original and are dropped; the generated coordinates
 * are the positions again. */
static void restore_source(Mesh *mesh, const DagCache::Source &src)
{
  const size_t nt = src.triangles.size() / 3;
  auto in_source = [&](const Attribute &attr) {
    for (const DagCache::Source::Attr &a : src.attrs) {
      if (a.std != ATTR_STD_NONE ? a.std == attr.std : a.name == attr.name) {
        return true;
      }
    }
    return false;
  };
  vector<Attribute *> drop;
  for (Attribute &attr : mesh->attributes.attributes) {
    const AttributeElement e = base_element(attr.element);
    if ((e == ATTR_ELEMENT_VERTEX || e == ATTR_ELEMENT_CORNER || e == ATTR_ELEMENT_FACE) &&
        !in_source(attr))
    {
      drop.push_back(&attr);
    }
  }
  bool had_generated = false;
  for (Attribute *attr : drop) {
    had_generated |= attr->std == ATTR_STD_GENERATED;
    mesh->attributes.remove(attr);
  }

  mesh->resize_mesh(int(src.num_verts), int(nt));
  std::copy(src.triangles.begin(), src.triangles.end(), mesh->get_triangles().data());
  std::copy(src.shader.begin(), src.shader.end(), mesh->get_shader().data());
  std::copy(src.smooth.begin(), src.smooth.end(), mesh->get_smooth().data());
  for (const DagCache::Source::Attr &a : src.attrs) {
    Attribute *attr = a.std != ATTR_STD_NONE ? mesh->attributes.find(a.std) :
                                               mesh->attributes.find(a.name);
    if (!attr || attr->data_sizeof() != a.size || size_t(attr->size) * a.size != a.bytes.size()) {
      LOG_WARNING << "Falcon cluster LOD: cannot put back attribute " << a.name << " of "
                  << mesh->name;
      continue;
    }
    memcpy(attr->data_for_write(), a.bytes.data(), a.bytes.size());
    attr->modified = true;
  }
  if (had_generated) {
    const Attribute *attr_P = mesh->attributes.find(ATTR_STD_POSITION);
    Attribute *attr_g = mesh->attributes.add(ATTR_STD_GENERATED);
    if (attr_P && attr_g) {
      std::copy_n(attr_P->data<packed_float3>(), attr_P->size, attr_g->data_for_write<packed_float3>());
    }
  }
  mesh->falcon_tri_cluster.clear();
  mesh->tag_triangles_modified();
  mesh->tag_shader_modified();
  mesh->tag_smooth_modified();
}

void FalconClusterLod::apply(Mesh *mesh)
{
  cut(mesh, false);
}

void FalconClusterLod::measure(Mesh *mesh)
{
  cut(mesh, true);
}

bool FalconClusterLod::wants_budget() const
{
  const FalconClusterLodState &st = *state;
  if (st.max_triangles == 0) {
    return false;
  }
  if (st.use_heat || st.offscreen) {
    static bool warned = false;
    if (!warned) {
      warned = true;
      LOG_WARNING << "Falcon cluster LOD: the triangle limit works with the camera rule only, "
                     "not with the cut by ray hits; no limit";
    }
    return false;
  }
  return true;
}

void FalconClusterLod::fit_budget()
{
  FalconClusterLodState &st = *state;
  st.budget_scale = 1.0f;
  if (st.budget_counts.empty()) {
    return;
  }
  /* The meshes not measured (not modified, already cut, or not cut-able) count as they are. */
  size_t other = 0;
  for (Geometry *geom : st.scene->geometry) {
    if (geom->is_mesh() && !st.budget_counts.count(static_cast<const Mesh *>(geom))) {
      other += static_cast<const Mesh *>(geom)->num_triangles();
    }
  }
  int chosen = kBudgetSteps - 1;
  size_t total = 0;
  for (int k = 0; k < kBudgetSteps; k++) {
    total = other;
    for (const auto &[mesh, counts] : st.budget_counts) {
      total += counts[k];
    }
    if (total <= st.max_triangles) {
      chosen = k;
      break;
    }
  }
  st.budget_scale = budget_step_scale(chosen);
  LOG_INFO << "Falcon cluster LOD: triangle limit " << st.max_triangles << ": allowed error "
           << st.pixels * st.budget_scale << " px (" << st.budget_scale << " times), " << total
           << " triangles" << (total > st.max_triangles ? " (does not fit even at the coarsest)" : "")
           << ", " << other << " of them in meshes not cut now";
}

void FalconClusterLod::cut(Mesh *mesh, const bool measure_only)
{
  FalconClusterLodState &st = *state;
  DagCache &cache = dag_cache();

  /* FALCON_CLUSTER_LOD_LIVE: a mesh still holding its last cut goes back to its original first
   * (before the checks below, which a cut with few triangles would fail). */
  bool restored_now = false;
  if (st.recut) {
    const DagCache::Source *src = nullptr;
    {
      const thread_scoped_lock lock(cache.mutex);
      const auto sig = cache.cut_signature.find(mesh);
      const auto it = cache.sources.find(mesh);
      if (sig != cache.cut_signature.end() && it != cache.sources.end() &&
          sig->second == mesh_signature(mesh))
      {
        src = &it->second;
      }
    }
    if (src) {
      const double t_restore = time_dt();
      restore_source(mesh, *src);
      restored_now = true;
      const thread_scoped_lock slock(st.stats_mutex);
      st.restored++;
      st.restore_seconds += time_dt() - t_restore;
    }
  }

  const size_t nt = mesh->num_triangles();
  const size_t nv = mesh->num_verts();
  if (nt < kMinTriangles || mesh->get_subdivision_type() != Mesh::SUBDIVISION_NONE ||
      mesh->has_motion_blur() || mesh->has_true_displacement())
  {
    return;
  }
  for (const Attribute &attr : mesh->attributes.attributes) {
    if (attr.has_motion() || (attr.element & ATTR_ELEMENT_IS_MOTION)) {
      return;
    }
  }
  const auto inst_it = st.instances.find(mesh);
  if (inst_it == st.instances.end()) {
    return;
  }
  /* For finding which mesh changes a picture (2026-11-12): FALCON_CLUSTER_LOD_ONLY=<name>,<name>
   * cuts only the meshes with these names. */
  if (const char *only = getenv("FALCON_CLUSTER_LOD_ONLY")) {
    const string list = string(",") + only + ",";
    if (list.find("," + string(mesh->name.c_str()) + ",") == string::npos) {
      return;
    }
  }
  {
    const thread_scoped_lock lock(cache.mutex);
    const auto it = cache.cut_signature.find(mesh);
    if (it != cache.cut_signature.end() && it->second == mesh_signature(mesh)) {
      const thread_scoped_lock slock(st.stats_mutex);
      st.skipped_cut++;
      return;
    }
  }

  const double t_start = time_dt();

  /* 1. Split vertices where the corner attributes, shader or smooth flag differ (vg_build
   *    expects seams as separate vertices, like the .vgin from Blender). */
  const int *tris = mesh->get_triangles().data();
  const int *shader = mesh->get_shader().data();
  const bool *smooth = mesh->get_smooth().data();
  const Attribute *attr_P = mesh->attributes.find(ATTR_STD_POSITION);

  vector<const Attribute *> corner_attrs;
  for (const Attribute &attr : mesh->attributes.attributes) {
    if (base_element(attr.element) == ATTR_ELEMENT_CORNER) {
      corner_attrs.push_back(&attr);
    }
  }

  struct Key {
    int v, shader;
    bool smooth;
    uint64_t corner_hash;
    bool operator==(const Key &o) const
    {
      return v == o.v && shader == o.shader && smooth == o.smooth && corner_hash == o.corner_hash;
    }
  };
  struct KeyHash {
    size_t operator()(const Key &k) const
    {
      return size_t(hash_bytes(&k.corner_hash,
                               sizeof(k.corner_hash),
                               (uint64_t(uint32_t(k.v)) << 32) ^ (uint64_t(k.shader) << 1) ^
                                   uint64_t(k.smooth)));
    }
  };

  std::unordered_map<Key, uint32_t, KeyHash> split_of;
  split_of.reserve(nv * 2);
  vector<int> sv_vert;      /* Split vertex -> Cycles vertex. */
  vector<int> sv_corner;    /* Split vertex -> a Cycles corner (triangle * 3 + k) with its values. */
  vector<uint32_t> split_idx(nt * 3);
  for (size_t c = 0; c < nt * 3; c++) {
    const size_t t = c / 3;
    uint64_t h = 1469598103934665603ull;
    for (const Attribute *attr : corner_attrs) {
      const size_t sz = attr->data_sizeof();
      h = hash_bytes(static_cast<const char *>(attr->data()) + c * sz, sz, h);
    }
    const Key key = {tris[c], shader[t], smooth[t], h};
    const auto [it, inserted] = split_of.emplace(key, uint32_t(sv_vert.size()));
    if (inserted) {
      sv_vert.push_back(tris[c]);
      sv_corner.push_back(int(c));
    }
    split_idx[c] = it->second;
  }
  const size_t nsv = sv_vert.size();

  /* Positions, normals (only weigh the simplification) and the first UV. */
  vector<float> pos(nsv * 3), nrm(nsv * 3, 0.0f);
  for (size_t s = 0; s < nsv; s++) {
    const float3 p = read_float3(attr_P, sv_vert[s]);
    pos[s * 3 + 0] = p.x;
    pos[s * 3 + 1] = p.y;
    pos[s * 3 + 2] = p.z;
  }
  const Attribute *attr_vN = mesh->attributes.find(ATTR_STD_VERTEX_NORMAL);
  const Attribute *attr_cN = mesh->attributes.find(ATTR_STD_CORNER_NORMAL);
  for (size_t s = 0; s < nsv; s++) {
    float3 n = zero_float3();
    if (attr_cN) {
      n = read_normal(attr_cN, sv_corner[s]);
    }
    else if (attr_vN) {
      n = read_normal(attr_vN, sv_vert[s]);
    }
    nrm[s * 3 + 0] = n.x;
    nrm[s * 3 + 1] = n.y;
    nrm[s * 3 + 2] = n.z;
  }
  vg::VertexAttrs va;
  va.uv0.assign(nsv * 2, 0.0f);
  va.uv1.assign(nsv * 2, 0.0f);
  va.col.assign(nsv, 0u);
  va.mat.resize(nsv);
  va.inst.resize(nsv);
  const Attribute *attr_uv = mesh->attributes.find(ATTR_STD_UV);
  const bool use_uv = attr_uv && base_element(attr_uv->element) == ATTR_ELEMENT_CORNER &&
                      attr_uv->data_sizeof() == sizeof(float) * 2;
  for (size_t s = 0; s < nsv; s++) {
    if (use_uv) {
      const float *uv = reinterpret_cast<const float *>(
          static_cast<const char *>(attr_uv->data()) + sv_corner[s] * attr_uv->data_sizeof());
      va.uv0[s * 2 + 0] = uv[0];
      va.uv0[s * 2 + 1] = uv[1];
    }
    va.mat[s] = uint32_t(shader[sv_corner[s] / 3]);
    /* vg_build does not read `inst`; it carries the split vertex through the copies that area
     * preservation appends, so every tree vertex maps back to a Cycles vertex and corner. */
    va.inst[s] = uint32_t(s);
  }

  /* 2. The cluster tree, shared by content. */
  uint64_t key = hash_bytes(pos.data(), pos.size() * sizeof(float));
  key = hash_bytes(split_idx.data(), split_idx.size() * sizeof(uint32_t), key);
  key = hash_bytes(nrm.data(), nrm.size() * sizeof(float), key);
  key = hash_bytes(va.uv0.data(), va.uv0.size() * sizeof(float), key);
  key = hash_bytes(va.mat.data(), va.mat.size() * sizeof(uint32_t), key);
  key = hash_bytes(&st.options_hash, sizeof(st.options_hash), key);

  std::shared_ptr<const vg::Dag> dag;
  {
    const thread_scoped_lock lock(cache.mutex);
    const auto it = cache.dags.find(key);
    if (it != cache.dags.end()) {
      dag = it->second;
    }
  }
  const bool reused = bool(dag);
  bool loaded = false, written = false;
  double build_seconds = 0.0, load_seconds = 0.0;
  string path;
  if (!st.cache_dir.empty()) {
    char name[32];
    snprintf(name, sizeof(name), "%016llx.vdag", (unsigned long long)key);
    path = st.cache_dir + "/" + name;
  }
  if (!dag && !path.empty()) {
    const double t_load = time_dt();
    auto from_disk = std::make_shared<vg::Dag>();
    if (vg::read_dag(path, *from_disk) && tree_fits(*from_disk, nsv)) {
      dag = from_disk;
      loaded = true;
      /* Mark as recently used for the size limit. */
      std::error_code ec;
      std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec);
    }
    load_seconds = time_dt() - t_load;
  }
  if (!dag) {
    const double t_build = time_dt();
    dag = std::make_shared<const vg::Dag>(vg::build_dag(pos, nrm, split_idx, st.options, &va));
    build_seconds = time_dt() - t_build;
    if (!path.empty()) {
      /* Write under a temporary name, then rename, so a reader never sees half a file. */
      const string tmp = path + ".tmp" + std::to_string(uint64_t(time_dt() * 1e6)) + "_" +
                         std::to_string(uint64_t(std::hash<std::thread::id>()(std::this_thread::get_id())));
      std::error_code ec;
      if (vg::write_dag(tmp, *dag)) {
        std::filesystem::rename(tmp, path, ec);
        written = !ec;
      }
      if (!written) {
        std::filesystem::remove(tmp, ec);
      }
    }
  }
  {
    const thread_scoped_lock lock(cache.mutex);
    cache.dags[key] = dag;
    cache.used[key] = true;
  }

  /* Triangle limit: only count the triangles of the camera rule cut at each step. */
  if (measure_only) {
    const vector<FalconClusterLodState::Instance> &minsts = inst_it->second;
    vector<size_t> counts(kBudgetSteps);
    for (int k = 0; k < kBudgetSteps; k++) {
      const float w = 1.0f / (st.pixels * budget_step_scale(k));
      size_t n = 0;
      for (const vg::Cluster &cl : dag->clusters) {
        if (st.projected(minsts, cl.lod_self, cl.self_error, w) <= 1.0f &&
            st.projected(minsts, cl.lod_parent, cl.parent_error, w) > 1.0f)
        {
          n += cl.triangle_count;
        }
      }
      counts[k] = (n == 0 || n >= nt) ? nt : n;
    }
    const thread_scoped_lock lock(st.stats_mutex);
    st.budget_counts[mesh] = std::move(counts);
    (reused ? st.reused : loaded ? st.loaded : st.built)++;
    st.written += written;
    st.build_seconds += build_seconds;
    st.load_seconds += load_seconds;
    return;
  }

  /* 3. The cut: a cluster is drawn when its own error is small enough and its parent's is not.
   *    Errors grow monotonically up the tree and the parent sphere encloses the children's, so
   *    exactly one cluster of each chain is chosen and neighbors meet on locked borders. */
  const double t_cut = time_dt();
  const vector<FalconClusterLodState::Instance> &insts = inst_it->second;
  const size_t ncl = dag->clusters.size();

  /* Cut by ray hits: each group of clusters (the clusters sharing an error sphere and error) gets
   * its own allowed screen error, heat_coarse / 2^steps (heat_fine at the most steps). The steps
   * grow with the hits of the clusters of a group and are passed down to the finer groups, then
   * made to grow up the tree, so the error over the allowed error still grows from a cluster to
   * its parent and one cluster of each chain is chosen, as without hits. Without hits the
   * allowed error is FALCON_CLUSTER_LOD for all groups. */
  vector<float> w_self, w_parent; /* 1 / allowed error. */
  bool heat_used = false, heat_missing = false;
  /* FALCON_VIEW: hits per sample of each cluster (camera side, from the lights, caustics). */
  std::unordered_map<uint32_t, float3> view_heat;
  size_t offscreen_groups = 0;
  if (st.offscreen) {
    /* Groups as in the cut by ray hits below. Active groups use the camera rule, the others the
     * coarsest level. Hit activity is passed down (a seen group's finer groups may be needed) and
     * all activity up (a parent is never coarser by rule than its child), so the allowed error
     * over the error stays monotonic up the tree. In-view activity is tested per group with its
     * own sphere and only passed up: a big parent in view does not make its children off screen
     * active. */
    const std::unordered_map<uint32_t, HeatHits> *hits = nullptr;
    if (st.has_hits) {
      const auto hit = st.heat.trees.find(key);
      if (hit != st.heat.trees.end()) {
        hits = &hit->second;
      }
    }
    if (hits) {
      auto group_of = [](const vg::Sphere &sp, const float e) {
        const float f[5] = {sp.center[0], sp.center[1], sp.center[2], sp.radius, e};
        return hash_bytes(f, sizeof(f));
      };
      std::unordered_map<uint64_t, uint32_t> group_index;
      vector<uint32_t> gs(ncl), gp(ncl);
      for (size_t i = 0; i < ncl; i++) {
        const vg::Cluster &cl = dag->clusters[i];
        gs[i] = group_index.emplace(group_of(cl.lod_self, cl.self_error), group_index.size())
                    .first->second;
        gp[i] = group_index.emplace(group_of(cl.lod_parent, cl.parent_error), group_index.size())
                    .first->second;
      }
      const size_t ng = group_index.size();
      /* 1 / allowed error of each group: the camera rule (in view, seen through mirrors and glass,
       * casting a seen caustic), offscreen_shadow_pixels (only blocking shadow rays), or about 0
       * (the coarsest level). */
      const float w_unseen = 1e-20f;
      const float w_rule = 1.0f / st.pixels;
      const float w_shadow = st.unseen_keep_shadow ? 1.0f / max(st.offscreen_shadow_pixels, st.pixels) :
                                                     w_unseen;
      vector<float> w_hit(ng, w_unseen), w_group(ng, w_unseen);
      for (const auto &[ci, h] : *hits) {
        if (ci >= ncl) {
          continue;
        }
        if (h.direct > 0.0f || h.caster > 0.0f) {
          w_hit[gp[ci]] = w_rule;
        }
        else if (h.shadow > 0.0f) {
          w_hit[gp[ci]] = max(w_hit[gp[ci]], w_shadow);
        }
      }
      vector<uint32_t> order(ncl);
      for (size_t i = 0; i < ncl; i++) {
        order[i] = uint32_t(i);
      }
      std::stable_sort(order.begin(), order.end(), [&](const uint32_t a, const uint32_t b) {
        return dag->clusters[a].level < dag->clusters[b].level;
      });
      for (auto it = order.rbegin(); it != order.rend(); ++it) {
        w_hit[gs[*it]] = max(w_hit[gs[*it]], w_hit[gp[*it]]);
      }
      vector<char> tested(ng, 0);
      for (size_t i = 0; i < ncl; i++) {
        const vg::Cluster &cl = dag->clusters[i];
        if (!tested[gs[i]]) {
          tested[gs[i]] = 1;
          w_group[gs[i]] = st.sphere_in_view(insts, cl.lod_self) ? w_rule : w_hit[gs[i]];
        }
        if (!tested[gp[i]]) {
          tested[gp[i]] = 1;
          w_group[gp[i]] = st.sphere_in_view(insts, cl.lod_parent) ? w_rule : w_hit[gp[i]];
        }
      }
      for (const uint32_t i : order) {
        w_group[gp[i]] = max(w_group[gp[i]], w_group[gs[i]]);
      }
      w_self.resize(ncl);
      w_parent.resize(ncl);
      for (size_t i = 0; i < ncl; i++) {
        w_self[i] = w_group[gs[i]];
        w_parent[i] = w_group[gp[i]];
      }
      for (size_t g = 0; g < ng; g++) {
        offscreen_groups += w_group[g] < w_rule ? 1 : 0;
      }
    }
    else {
      const thread_scoped_lock slock(st.stats_mutex);
      st.offscreen_nohits++;
    }
  }
  else if (st.use_heat) {
    const auto hit = st.heat.trees.find(key);
    if (hit == st.heat.trees.end()) {
      heat_missing = true;
    }
    else {
      heat_used = true;
      auto group_of = [](const vg::Sphere &sp, const float e) {
        const float f[5] = {sp.center[0], sp.center[1], sp.center[2], sp.radius, e};
        return hash_bytes(f, sizeof(f));
      };
      std::unordered_map<uint64_t, uint32_t> group_index;
      vector<uint32_t> gs(ncl), gp(ncl);
      for (size_t i = 0; i < ncl; i++) {
        const vg::Cluster &cl = dag->clusters[i];
        gs[i] = group_index.emplace(group_of(cl.lod_self, cl.self_error), group_index.size())
                    .first->second;
        gp[i] = group_index.emplace(group_of(cl.lod_parent, cl.parent_error), group_index.size())
                    .first->second;
      }
      vector<int> steps(group_index.size(), 0);
      vector<char> seen(group_index.size(), 0);
      const float inv_samples = 1.0f / float(st.heat.samples);
      const float inv_light_samples = 1.0f / float(max(st.heat.light_samples, 1));
      for (const auto &[ci, h] : hit->second) {
        if (ci < ncl) {
          const float per_sample = ((h.direct + h.other * st.heat_scale +
                                     h.shadow * st.heat_shadow_scale) *
                                        inv_samples +
                                    (h.light * st.heat_light_scale + h.caster) *
                                        inv_light_samples) *
                                   st.heat_pixel_ratio;
          const int s = min(int(ceilf(log2f(1.0f + per_sample))), st.heat_levels);
          steps[gp[ci]] = max(steps[gp[ci]], s);
          /* Seen: by the camera, or casting a caustic that lands where the camera sees. A caustic
           * landing alone does not count: one landing where no camera ray goes needs no detail
           * (2026-11-13, before it kept such clusters and cut the casters of seen caustics
           * coarsest). */
          if (h.direct > 0.0f || h.caster > 0.0f || (st.unseen_keep_shadow && h.shadow > 0.0f))
          {
            seen[gp[ci]] = 1;
          }
          if (FalconClusterLod::view_enabled()) {
            view_heat[ci] = make_float3((h.direct + h.other * st.heat_scale +
                                         h.shadow * st.heat_shadow_scale) *
                                            inv_samples * st.heat_pixel_ratio,
                                        h.light * inv_light_samples * st.heat_pixel_ratio,
                                        (h.caustic + h.caster) * inv_light_samples *
                                            st.heat_pixel_ratio);
          }
        }
      }
      vector<uint32_t> order(ncl);
      for (size_t i = 0; i < ncl; i++) {
        order[i] = uint32_t(i);
      }
      std::stable_sort(order.begin(), order.end(), [&](const uint32_t a, const uint32_t b) {
        return dag->clusters[a].level < dag->clusters[b].level;
      });
      /* Seen is passed down and up like the steps, so a seen group never has an unseen parent
       * and the error over the allowed error still grows up the tree. */
      for (auto it = order.rbegin(); it != order.rend(); ++it) {
        steps[gs[*it]] = max(steps[gs[*it]], steps[gp[*it]]);
        seen[gs[*it]] |= seen[gp[*it]];
      }
      for (const uint32_t i : order) {
        steps[gp[i]] = max(steps[gp[i]], steps[gs[i]]);
        seen[gp[i]] |= seen[gs[i]];
      }
      /* Unseen: an allowed error so large that only the root's parent (kRootError) is over it, so
       * the coarsest cluster of each chain is chosen. Not 0: 0 * kRootError could be NaN. */
      const float w_unseen = 1e-20f;
      w_self.resize(ncl);
      w_parent.resize(ncl);
      for (size_t i = 0; i < ncl; i++) {
        w_self[i] = (st.unseen_coarsest && !seen[gs[i]]) ? w_unseen :
                                                            ldexpf(1.0f, steps[gs[i]]) /
                                                                st.heat_coarse;
        w_parent[i] = (st.unseen_coarsest && !seen[gp[i]]) ? w_unseen :
                                                              ldexpf(1.0f, steps[gp[i]]) /
                                                                  st.heat_coarse;
      }
    }
  }

  vector<uint32_t> cut_idx;
  vector<uint32_t> cut_cluster; /* Tree cluster of each cut triangle. */
  size_t unseen_tris = 0;        /* Of them, cut at the coarsest level as unseen. */
  for (size_t i = 0; i < ncl; i++) {
    const vg::Cluster &cl = dag->clusters[i];
    const float ws = (w_self.empty() ? 1.0f / st.pixels : w_self[i]) / st.budget_scale;
    const float wp = (w_parent.empty() ? 1.0f / st.pixels : w_parent[i]) / st.budget_scale;
    if (st.projected(insts, cl.lod_self, cl.self_error, ws) <= 1.0f &&
        st.projected(insts, cl.lod_parent, cl.parent_error, wp) > 1.0f)
    {
      cut_idx.insert(cut_idx.end(),
                     dag->indices.begin() + cl.index_offset,
                     dag->indices.begin() + cl.index_offset + size_t(cl.triangle_count) * 3);
      cut_cluster.insert(cut_cluster.end(), cl.triangle_count, uint32_t(i));
      if (!w_self.empty() && w_self[i] < 1e-10f) {
        unseen_tris += cl.triangle_count;
      }
    }
  }
  const size_t new_nt = cut_idx.size() / 3;
  /* Meshes the cut would not make smaller are kept whole. When writing ray hits (the prepass) or
   * with FALCON_VIEW they are still replaced by their clusters (the same triangles), so the hits
   * on them are counted per cluster and the passes show them (2026-11-13: before, such meshes
   * had no hits in the file and the final render cut them by the camera rule). */
  const bool keep_same = (heat_count_enabled(st.scene) || view_enabled()) && new_nt == nt;
  if (new_nt == 0 || (new_nt >= nt && !keep_same)) {
    const thread_scoped_lock lock(st.stats_mutex);
    st.kept_whole++;
    st.kept_tris += nt;
    return;
  }

  /* Compact the tree vertices the cut uses. */
  const size_t dag_nv = dag->positions.size() / 3;
  vector<int> remap(dag_nv, -1);
  vector<uint32_t> new_src; /* New vertex -> tree vertex. */
  for (uint32_t &d : cut_idx) {
    if (remap[d] < 0) {
      remap[d] = int(new_src.size());
      new_src.push_back(d);
    }
  }
  const size_t new_nv = new_src.size();
  auto split_of_tree = [&](const uint32_t d) { return dag->attrs.inst[d]; };

  /* 4. Rewrite the mesh: save the attribute data, resize, then gather from the saved data. */
  struct Saved {
    Attribute *attr;
    AttributeElement element;
    size_t size;
    vector<char> bytes;
  };
  vector<Saved> saved;
  for (Attribute &attr : mesh->attributes.attributes) {
    const AttributeElement e = base_element(attr.element);
    if (e != ATTR_ELEMENT_VERTEX && e != ATTR_ELEMENT_CORNER && e != ATTR_ELEMENT_FACE) {
      continue;
    }
    const size_t sz = attr.data_sizeof();
    const char *src = static_cast<const char *>(attr.data());
    saved.push_back({&attr, e, sz, vector<char>(src, src + size_t(attr.size) * sz)});
  }
  const array<int> old_shader = mesh->get_shader();
  const array<bool> old_smooth = mesh->get_smooth();
  /* FALCON_CLUSTER_LOD_LIVE: the original triangles, for the kept source. */
  const bool keep_source = live_samples() > 0 && !restored_now;
  array<int> old_tris;
  if (keep_source) {
    old_tris = mesh->get_triangles();
  }

  mesh->resize_mesh(int(new_nv), int(new_nt));

  int *new_tris = mesh->get_triangles().data();
  int *new_shader = mesh->get_shader().data();
  bool *new_smooth = mesh->get_smooth().data();
  for (size_t c = 0; c < new_nt * 3; c++) {
    new_tris[c] = remap[cut_idx[c]];
  }
  for (size_t t = 0; t < new_nt; t++) {
    const int src_tri = sv_corner[split_of_tree(cut_idx[t * 3])] / 3;
    new_shader[t] = old_shader[src_tri];
    new_smooth[t] = old_smooth[src_tri];
  }

  for (Saved &sv : saved) {
    char *dst = static_cast<char *>(sv.attr->data_for_write());
    const char *src = sv.bytes.data();
    const size_t sz = sv.size;
    if (sv.element == ATTR_ELEMENT_VERTEX) {
      for (size_t i = 0; i < new_nv; i++) {
        memcpy(dst + i * sz, src + size_t(sv_vert[split_of_tree(new_src[i])]) * sz, sz);
      }
      if (sv.attr->std == ATTR_STD_POSITION) {
        /* Area preservation moves some vertices: take the tree's positions. */
        for (size_t i = 0; i < new_nv; i++) {
          memcpy(dst + i * sz, &dag->positions[size_t(new_src[i]) * 3], sizeof(float) * 3);
        }
      }
    }
    else if (sv.element == ATTR_ELEMENT_CORNER) {
      for (size_t c = 0; c < new_nt * 3; c++) {
        memcpy(dst + c * sz, src + size_t(sv_corner[split_of_tree(cut_idx[c])]) * sz, sz);
      }
    }
    else {
      for (size_t t = 0; t < new_nt; t++) {
        memcpy(dst + t * sz, src + size_t(sv_corner[split_of_tree(cut_idx[t * 3])] / 3) * sz, sz);
      }
    }
    sv.attr->modified = true;
  }
  mesh->tag_triangles_modified();
  mesh->tag_shader_modified();
  mesh->tag_smooth_modified();
  /* The cut is written cluster by cluster, so each cluster is one run of triangles. */
  mesh->falcon_tri_cluster = cut_cluster;

  DagCache::Source source;
  if (keep_source) {
    source.key = key;
    source.num_verts = nv;
    source.triangles = std::move(old_tris);
    source.shader = old_shader;
    source.smooth = old_smooth;
    for (Saved &sv : saved) {
      source.attrs.push_back({sv.attr->std, sv.attr->name, sv.element, sv.size, std::move(sv.bytes)});
    }
  }

  const double t_end = time_dt();
  {
    const thread_scoped_lock lock(cache.mutex);
    cache.cut_signature[mesh] = mesh_signature(mesh);
    cache.cut_owner[mesh] = st.scene;
    if (surface_cache_mode() == 1) {
      vector<uint8_t> &flags = cache.coarse[mesh];
      flags.assign(new_nt, 0);
      if (!w_self.empty()) {
        for (size_t t = 0; t < new_nt; t++) {
          flags[t] = w_self[cut_cluster[t]] < 1e-10f ? 1 : 0;
        }
      }
    }
    if (keep_source) {
      cache.sources[mesh] = std::move(source);
    }
    if (heat_count_enabled(st.scene) || view_enabled()) {
      DagCache::CutInfo &info = cache.cut_info[mesh];
      info.key = key;
      info.name = mesh->name.string();
      if (view_enabled()) {
        info.view.assign(size_t(FALCON_VIEW_STRIDE) * cut_cluster.size(), 0.0f);
        for (size_t t = 0; t < cut_cluster.size(); t++) {
          const uint32_t c = cut_cluster[t];
          float *v = info.view.data() + size_t(FALCON_VIEW_STRIDE) * t;
          /* Color of the cluster: a hash of the tree and the cluster, kept as float bits. */
          const uint hash = hash_uint2(uint(key ^ (key >> 32)), c) | 1u;
          memcpy(&v[0], &hash, sizeof(hash));
          v[1] = float(dag->clusters[c].level);
          const auto vh = view_heat.find(c);
          if (vh != view_heat.end()) {
            v[2] = vh->second.x;
            v[3] = vh->second.y;
            v[4] = vh->second.z;
          }
          v[5] = heat_used ? 1.0f : 0.0f;
        }
      }
      info.tri_cluster = std::move(cut_cluster);
    }
    else {
      cache.cut_info.erase(mesh);
    }
  }
  {
    const thread_scoped_lock lock(st.stats_mutex);
    st.heat_meshes += heat_used;
    st.unseen_tris += unseen_tris;
    if (st.offscreen) {
      st.offscreen_tris += unseen_tris;
      (void)offscreen_groups;
    }
    st.heat_missing += heat_missing;
    st.meshes++;
    st.tris_in += nt;
    st.tris_out += new_nt;
    (reused ? st.reused : loaded ? st.loaded : st.built)++;
    st.written += written;
    st.build_seconds += build_seconds;
    st.load_seconds += load_seconds;
    st.cut_seconds += t_end - t_cut;
  }
  LOG_INFO << "Falcon cluster LOD: " << mesh->name << " " << nt << " -> " << new_nt
           << " triangles (" << dag->clusters.size() << " clusters, " << dag->levels.size()
           << " levels, " << insts.size() << " instances, tree "
           << (reused ? "reused" : loaded ? "loaded" : "built") << " "
           << (loaded ? load_seconds : build_seconds) << " s, total "
           << (t_end - t_start) << " s)";
}

void FalconClusterLod::end()
{
  FalconClusterLodState &st = *state;
  DagCache &cache = dag_cache();
  {
    const thread_scoped_lock lock(cache.mutex);
    std::unordered_map<const Mesh *, bool> alive;
    for (Geometry *geom : st.scene->geometry) {
      alive[static_cast<const Mesh *>(geom)] = true;
    }
    /* FALCON_CLUSTER_LOD_LIVE: the trees of living cut meshes stay for cutting them again. */
    for (const auto &[mesh, src] : cache.sources) {
      if (alive.count(mesh)) {
        cache.used[src.key] = true;
      }
    }
    for (auto it = cache.dags.begin(); it != cache.dags.end();) {
      it = cache.used.count(it->first) ? std::next(it) : cache.dags.erase(it);
    }
    /* Only the meshes this scene cut and no longer has. */
    auto gone = [&](const Mesh *mesh) {
      if (alive.count(mesh)) {
        return false;
      }
      const auto o = cache.cut_owner.find(mesh);
      return o == cache.cut_owner.end() || o->second == st.scene;
    };
    for (auto it = cache.cut_signature.begin(); it != cache.cut_signature.end();) {
      it = gone(it->first) ? cache.cut_signature.erase(it) : std::next(it);
    }
    for (auto it = cache.cut_info.begin(); it != cache.cut_info.end();) {
      it = gone(it->first) ? cache.cut_info.erase(it) : std::next(it);
    }
    for (auto it = cache.sources.begin(); it != cache.sources.end();) {
      it = gone(it->first) ? cache.sources.erase(it) : std::next(it);
    }
    for (auto it = cache.coarse.begin(); it != cache.coarse.end();) {
      it = gone(it->first) ? cache.coarse.erase(it) : std::next(it);
    }
    /* The camera these meshes were cut for (only when something was cut: an update for another
     * reason does not change the cut). */
    if (st.meshes > 0 || st.restored > 0) {
      cache.cut_camera[st.scene] = {st.cam_pos, st.scene->camera->get_fov(),
                                    st.scene->camera->get_full_width(), st.has_hits};
    }
    for (auto it = cache.cut_owner.begin(); it != cache.cut_owner.end();) {
      it = (!alive.count(it->first) && it->second == st.scene) ? cache.cut_owner.erase(it) :
                                                                  std::next(it);
    }
  }
  if (st.written && !st.cache_dir.empty()) {
    prune_disk_cache(st.cache_dir, st.cache_max_size);
  }
  LOG_INFO << "Falcon cluster LOD: " << st.meshes << " meshes cut, " << st.tris_in << " -> "
           << st.tris_out << " triangles, trees built " << st.built << " ("
           << st.build_seconds << " s, " << st.written << " saved) loaded " << st.loaded << " ("
           << st.load_seconds << " s) reused " << st.reused << ", cut " << st.cut_seconds
           << " s, already cut " << st.skipped_cut << ", put back for cutting again "
           << st.restored << " (" << st.restore_seconds << " s), kept whole " << st.kept_whole << " ("
           << st.kept_tris << " triangles; all cut-able meshes " << (st.tris_in + st.kept_tris)
           << " -> " << (st.tris_out + st.kept_tris) << ")";
  if (st.offscreen) {
    LOG_INFO << "Falcon cluster LOD: off screen and unseen at the coarsest level "
             << st.offscreen_tris << " triangles, meshes without hits (camera rule) "
             << st.offscreen_nohits;
  }
  if (st.use_heat) {
    LOG_INFO << "Falcon cluster LOD: cut by ray hits " << st.heat_meshes << " meshes, "
             << st.heat_missing << " meshes not in the hit file (camera rule), unseen (coarsest) "
             << (st.unseen_coarsest ? std::to_string(st.unseen_tris) + " triangles" :
                                      string("off"))
             << (st.unseen_keep_shadow ? ", shadow casters kept" : "");
  }
}

bool FalconClusterLod::heat_out_enabled()
{
  return heat_out_path() != nullptr;
}

int FalconClusterLod::surface_cache_mode()
{
  static const int mode = [] {
    const char *e = getenv("FALCON_SURFACE_CACHE");
    return e ? clamp(atoi(e), 0, 2) : 0;
  }();
  return mode;
}

size_t FalconClusterLod::surface_cache_fill_coarse(Scene *scene,
                                                   uint *bits,
                                                   const size_t num_triangles)
{
  DagCache &cache = dag_cache();
  const thread_scoped_lock lock(cache.mutex);
  size_t n = 0;
  for (Geometry *geom : scene->geometry) {
    if (!geom->is_mesh()) {
      continue;
    }
    const Mesh *mesh = static_cast<const Mesh *>(geom);
    const auto it = cache.coarse.find(mesh);
    if (it == cache.coarse.end() || it->second.size() != mesh->num_triangles() ||
        mesh->prim_offset + it->second.size() > num_triangles)
    {
      continue;
    }
    for (size_t t = 0; t < it->second.size(); t++) {
      if (it->second[t]) {
        const size_t prim = mesh->prim_offset + t;
        bits[prim >> 5] |= 1u << (prim & 31);
        n++;
      }
    }
  }
  return n;
}

bool FalconClusterLod::live_offscreen(const Scene *scene)
{
  return offscreen_enabled() && live_samples() > 0 && !scene->params.background;
}

bool FalconClusterLod::heat_count_enabled(const Scene *scene)
{
  return heat_out_path() != nullptr || live_offscreen(scene);
}

void FalconClusterLod::live_heat_reset(Scene *scene)
{
  device_vector<float> &heat = scene->dscene.falcon_cluster_heat;
  if (heat.size() != 0 && live_offscreen(scene)) {
    heat.zero_to_device();
  }
}

int FalconClusterLod::live_samples()
{
  /* From the environment when FALCON_CLUSTER_LOD is set there (the test scripts), else from the
   * panel. */
  static const int env_samples = [] {
    const char *lod = getenv("FALCON_CLUSTER_LOD");
    const char *e = getenv("FALCON_CLUSTER_LOD_LIVE");
    return (lod && atof(lod) > 0.0 && e) ? max(atoi(e), 0) : 0;
  }();
  if (getenv("FALCON_CLUSTER_LOD")) {
    return env_samples;
  }
  const FalconClusterSettings ui = get_settings();
  return (ui.enabled && ui.pixels > 0.0f) ? max(ui.live_samples, 0) : 0;
}

bool FalconClusterLod::live_wants_recut(Scene *scene)
{
  const char *move_env = env_set("FALCON_CLUSTER_LOD_LIVE_MOVE");
  const float move = move_env ? max(float(atof(move_env)), 0.0f) :
                     getenv("FALCON_CLUSTER_LOD") ? 0.05f :
                                                   max(get_settings().live_move, 0.0f);
  DagCache &cache = dag_cache();
  const thread_scoped_lock lock(cache.mutex);
  const auto it = cache.cut_camera.find(scene);
  if (it == cache.cut_camera.end()) {
    return false;
  }
  bool has_source = false;
  for (const auto &[mesh, owner] : cache.cut_owner) {
    if (owner == scene && cache.sources.count(mesh)) {
      has_source = true;
      break;
    }
  }
  if (!has_source) {
    return false;
  }
  const Camera *cam = scene->camera;
  const Transform &m = cam->get_matrix();
  const float3 pos = transform_get_column(&m, 3);
  const DagCache::CutCamera &c = it->second;
  if (live_offscreen(scene) && !c.with_hits) {
    return true;
  }
  return len(pos - c.pos) > move || fabsf(cam->get_fov() - c.fov) > 0.01f * c.fov ||
         cam->get_full_width() != c.width;
}

void FalconClusterLod::live_tag_recut(Scene *scene, const int samples)
{
  /* Off screen: the hits of the samples since the camera stopped (zeroed by live_heat_reset). */
  if (live_offscreen(scene) && scene->dscene.falcon_cluster_heat.size() != 0) {
    HeatFile heat;
    gather_heat(scene, heat, max(samples, 1), 0);
    const thread_scoped_lock lock(dag_cache().mutex);
    live_heat()[scene] = std::move(heat);
  }
  DagCache &cache = dag_cache();
  const thread_scoped_lock lock(cache.mutex);
  size_t n = 0;
  for (Geometry *geom : scene->geometry) {
    if (!geom->is_mesh()) {
      continue;
    }
    const Mesh *mesh = static_cast<const Mesh *>(geom);
    const auto o = cache.cut_owner.find(mesh);
    if (o != cache.cut_owner.end() && o->second == scene && cache.sources.count(mesh)) {
      geom->tag_update(scene, true);
      static_cast<Mesh *>(geom)->tag_triangles_modified();
      n++;
    }
  }
  if (n) {
    cache.recut_pending[scene] = true;
  }
  LOG_INFO << "Falcon cluster LOD: the camera moved, cutting " << n << " meshes again";
}

bool FalconClusterLod::heat_light_enabled()
{
  const char *e = getenv("FALCON_CLUSTER_LOD_HEAT_LIGHT");
  return heat_out_enabled() && e && atoi(e) != 0;
}

int FalconClusterLod::caustic_capacity()
{
  const char *e = getenv("FALCON_CLUSTER_LOD_CAUSTIC_CAP");
  return (e && *e) ? max(atoi(e), 0) : (1 << 22);
}

bool FalconClusterLod::view_enabled()
{
  static const bool on = [] {
    const char *e = getenv("FALCON_VIEW");
    return e && atoi(e) != 0;
  }();
  return on;
}

void FalconClusterLod::view_fill(Scene *scene, float *data, const size_t num_triangles)
{
  heat_place(scene);
  DagCache &cache = dag_cache();
  const thread_scoped_lock lock(cache.mutex);
  /* Only the meshes of this scene, at their own prim_offset: the cut_info is shared by all
   * sessions (several viewports at once), and their heat_place calls reset each other's
   * prim_offset there (2026-11-13: 3 of 4 viewports showed no clusters). */
  vector<std::pair<const DagCache::CutInfo *, size_t>> meshes;
  for (Geometry *geom : scene->geometry) {
    if (!geom->is_mesh()) {
      continue;
    }
    const Mesh *mesh = static_cast<const Mesh *>(geom);
    const auto it = cache.cut_info.find(mesh);
    if (it == cache.cut_info.end() || it->second.tri_cluster.size() != mesh->num_triangles()) {
      continue;
    }
    const size_t nt = it->second.view.size() / FALCON_VIEW_STRIDE;
    if (mesh->prim_offset + nt > num_triangles) {
      continue;
    }
    meshes.emplace_back(&it->second, mesh->prim_offset);
  }
  /* Hits are shown on a log scale, each kind up to its most hit cluster in the scene. */
  float max_hits[3] = {0.0f, 0.0f, 0.0f};
  for (const auto &[info, prim_offset] : meshes) {
    for (size_t i = 0; i + FALCON_VIEW_STRIDE <= info->view.size(); i += FALCON_VIEW_STRIDE) {
      for (int k = 0; k < 3; k++) {
        max_hits[k] = max(max_hits[k], info->view[i + 2 + k]);
      }
    }
  }
  float inv_log[3];
  for (int k = 0; k < 3; k++) {
    inv_log[k] = (max_hits[k] > 0.0f) ? 1.0f / log2f(1.0f + max_hits[k]) : 0.0f;
  }
  size_t filled = 0;
  for (const auto &[info, prim_offset] : meshes) {
    const size_t nt = info->view.size() / FALCON_VIEW_STRIDE;
    float *dst = data + size_t(FALCON_VIEW_STRIDE) * prim_offset;
    for (size_t t = 0; t < nt; t++) {
      const float *v = info->view.data() + size_t(FALCON_VIEW_STRIDE) * t;
      float *d = dst + size_t(FALCON_VIEW_STRIDE) * t;
      d[0] = v[0];
      d[1] = v[1];
      d[2] = log2f(1.0f + v[2]) * inv_log[0];
      d[3] = log2f(1.0f + v[3]) * inv_log[1];
      d[4] = log2f(1.0f + v[4]) * inv_log[2];
      d[5] = v[5];
    }
    filled += nt;
  }
  LOG_INFO << "Falcon view: " << filled << " of " << num_triangles
           << " triangles are cut clusters, most hits per sample of a cluster: camera side "
           << max_hits[0] << ", from the lights " << max_hits[1] << ", caustics " << max_hits[2];
}

/* Image size of the render counting the hits (set in heat_place, written in save_heat, when the
 * camera may be gone). */
static double heat_pixels = 0.0;

void FalconClusterLod::heat_place(Scene *scene)
{
  heat_pixels = double(max(scene->camera->get_full_width(), 1)) *
                double(max(scene->camera->get_full_height(), 1));
  DagCache &cache = dag_cache();
  const thread_scoped_lock lock(cache.mutex);
  for (auto &[mesh, info] : cache.cut_info) {
    info.prim_offset = SIZE_MAX;
  }
  for (Geometry *geom : scene->geometry) {
    if (!geom->is_mesh()) {
      continue;
    }
    const Mesh *mesh = static_cast<const Mesh *>(geom);
    const auto it = cache.cut_info.find(mesh);
    if (it != cache.cut_info.end() && it->second.tri_cluster.size() == mesh->num_triangles()) {
      it->second.prim_offset = mesh->prim_offset;
    }
  }
}

/* The hits counted on the device, summed per tree and cluster (instances of one mesh, and meshes
 * with the same content, share a tree). Returns the names of the trees for the file. */
static std::map<uint64_t, string> gather_heat(Scene *scene,
                                              HeatFile &out,
                                              const int samples,
                                              const int light_samples)
{
  device_vector<float> &heat = scene->dscene.falcon_cluster_heat;
  heat.copy_from_device();
  const float *data = heat.data();
  const size_t n = heat.size() / 5; /* Triangles: five counts each. */
  out.samples = samples;
  out.light_samples = light_samples;
  out.pixels = heat_pixels;
  std::map<uint64_t, std::pair<string, std::map<uint32_t, HeatHits>>> trees;
  double total = 0.0, total_all = 0.0, total_direct = 0.0, total_shadow = 0.0;
  double total_light = 0.0, total_caustic = 0.0;
  for (size_t i = 0; i < 5 * n; i++) {
    total_all += data[i];
  }
  size_t num_info = 0, num_skipped = 0;
  /* Triangle ranges of the cut meshes, to find the tree and cluster of a triangle. */
  struct Range {
    size_t begin, end;
    uint64_t key;
    const vector<uint32_t> *tri_cluster;
  };
  vector<Range> ranges;
  double total_caster = 0.0;
  size_t caustic_landings = 0, caustic_seen = 0, caustic_lost = 0;
  {
    DagCache &cache = dag_cache();
    const thread_scoped_lock lock(cache.mutex);
    for (const auto &[mesh, info] : cache.cut_info) {
      if (info.prim_offset == SIZE_MAX || info.prim_offset + info.tri_cluster.size() > n) {
        num_skipped++;
        continue;
      }
      num_info++;
      ranges.push_back(
          {info.prim_offset, info.prim_offset + info.tri_cluster.size(), info.key, &info.tri_cluster});
      auto &tree = trees[info.key];
      tree.first = info.name;
      for (size_t t = 0; t < info.tri_cluster.size(); t++) {
        const float *c = data + 5 * (info.prim_offset + t);
        if (c[0] > 0.0f || c[1] > 0.0f || c[2] > 0.0f || c[3] > 0.0f || c[4] > 0.0f) {
          HeatHits &hits = tree.second[info.tri_cluster[t]];
          hits.direct += c[0];
          hits.other += c[1];
          hits.shadow += c[2];
          hits.light += c[3];
          hits.caustic += c[4];
          total += c[0] + c[1] + c[2] + c[3];
          total_direct += c[0];
          total_shadow += c[2];
          total_light += c[3];
          total_caustic += c[4];
        }
      }
    }

    /* Casters: a caustic path that lands on a cluster the camera sees (direct hits) counts once
     * for the cluster of the first and of the last surface it bounced off (one when the same).
     * Landings on meshes that are not clustered (floors and walls of a few triangles) are seen
     * when that triangle has direct hits. */
    device_vector<uint> &pairs = scene->dscene.falcon_cluster_caustic;
    if (pairs.size() > 1) {
      pairs.copy_from_device();
      const uint *p = pairs.data();
      const size_t cap = (pairs.size() - 1) / 3;
      caustic_landings = p[0];
      const size_t num = min(size_t(p[0]), cap);
      caustic_lost = size_t(p[0]) - num;
      std::sort(ranges.begin(), ranges.end(), [](const Range &a, const Range &b) {
        return a.begin < b.begin;
      });
      auto find = [&](const uint prim, uint64_t &key, uint32_t &cluster) {
        auto it = std::upper_bound(
            ranges.begin(), ranges.end(), size_t(prim), [](const size_t v, const Range &r) {
              return v < r.begin;
            });
        if (it == ranges.begin()) {
          return false;
        }
        --it;
        if (prim >= it->end) {
          return false;
        }
        key = it->key;
        cluster = (*it->tri_cluster)[prim - it->begin];
        return true;
      };
      for (size_t i = 0; i < num; i++) {
        uint64_t key;
        uint32_t cluster;
        const uint landing_prim = p[1 + 3 * i];
        if (find(landing_prim, key, cluster)) {
          const auto &landing = trees[key].second;
          const auto lit = landing.find(cluster);
          if (lit == landing.end() || !(lit->second.direct > 0.0f)) {
            continue;
          }
        }
        else if (!(landing_prim < n && data[5 * size_t(landing_prim)] > 0.0f)) {
          continue;
        }
        caustic_seen++;
        uint64_t key0 = 0, key1 = 0;
        uint32_t cl0 = 0, cl1 = 0;
        const bool has0 = find(p[2 + 3 * i], key0, cl0);
        const bool has1 = find(p[3 + 3 * i], key1, cl1);
        if (has0) {
          trees[key0].second[cl0].caster += 1.0f;
          total_caster += 1.0;
        }
        if (has1 && !(has0 && key1 == key0 && cl1 == cl0)) {
          trees[key1].second[cl1].caster += 1.0f;
          total_caster += 1.0;
        }
      }
    }
  }

  std::map<uint64_t, string> names;
  for (const auto &[key, tree] : trees) {
    names[key] = tree.first;
    auto &dst = out.trees[key];
    for (const auto &[cluster, h] : tree.second) {
      dst[cluster] = h;
    }
  }
  LOG_INFO << "Falcon cluster LOD: gathered ray hits of " << trees.size() << " trees (" << samples
           << " samples + " << light_samples << " from lights, total " << total << " (direct "
           << total_direct << ", shadow " << total_shadow << ", from lights " << total_light
           << ", caustic " << total_caustic << ") of " << total_all << "; caustic landings "
           << caustic_landings << " (" << caustic_seen << " seen, " << caustic_lost
           << " over the room), caster hits " << total_caster << " on " << n << " triangles; "
           << num_info << " meshes, " << num_skipped << " skipped)";
  return names;
}

void FalconClusterLod::save_heat(Scene *scene)
{
  const char *path = heat_out_path();
  if (!path || scene->dscene.falcon_cluster_heat.size() == 0) {
    return;
  }
  const int all_samples = max(scene->integrator->get_aa_samples(), 1);
  /* With rays from the lights, odd samples started from a light (falcon_heat_light.h). */
  const int light_samples = heat_light_enabled() ? all_samples / 2 : 0;
  const int samples = max(all_samples - light_samples, 1);
  HeatFile heat;
  const std::map<uint64_t, string> names = gather_heat(scene, heat, samples, light_samples);

  const string tmp = string(path) + ".tmp";
  {
    std::ofstream f(tmp);
    f << "# Falcon cluster LOD ray hits per tree and cluster: <cluster> <direct or through "
         "mirror/glass> <others, weighted> <blocking shadow rays, weighted> <from the lights, "
         "weighted> <where caustics land> <caustics cast that land where the camera sees>\n";
    f << "samples " << samples << "\n";
    f << "light_samples " << light_samples << "\n";
    f << "pixels " << heat_pixels << "\n";
    char key_hex[32];
    for (const auto &[key, tree] : std::map<uint64_t, std::unordered_map<uint32_t, HeatHits>>(
             heat.trees.begin(), heat.trees.end()))
    {
      snprintf(key_hex, sizeof(key_hex), "%016llx", (unsigned long long)key);
      const auto nit = names.find(key);
      f << "mesh " << key_hex << " " << (nit != names.end() ? nit->second : string()) << "\n";
      for (const auto &[cluster, h] :
           std::map<uint32_t, HeatHits>(tree.begin(), tree.end()))
      {
        f << cluster << " " << h.direct << " " << h.other << " " << h.shadow << " " << h.light
          << " " << h.caustic << " " << h.caster << "\n";
      }
    }
  }
  std::error_code ec;
  std::filesystem::rename(tmp, path, ec);
  LOG_INFO << "Falcon cluster LOD: wrote ray hits of " << heat.trees.size() << " trees to " << path
           << (ec ? " FAILED" : "");
}

#else /* !WITH_FALCON_CLUSTER_LOD */

struct FalconClusterLodState {};
FalconClusterLod::FalconClusterLod() = default;
FalconClusterLod::~FalconClusterLod() = default;
unique_ptr<FalconClusterLod> FalconClusterLod::begin(Scene * /*scene*/)
{
  if (getenv("FALCON_CLUSTER_LOD")) {
    LOG_WARNING << "Falcon cluster LOD: FALCON_CLUSTER_LOD is set but not built in";
  }
  return nullptr;
}
void FalconClusterLod::apply(Mesh * /*mesh*/) {}
void FalconClusterLod::measure(Mesh * /*mesh*/) {}
void FalconClusterLod::cut(Mesh * /*mesh*/, bool /*measure_only*/) {}
bool FalconClusterLod::wants_budget() const
{
  return false;
}
void FalconClusterLod::fit_budget() {}
void FalconClusterLod::end() {}
bool FalconClusterLod::heat_out_enabled()
{
  return false;
}
int FalconClusterLod::live_samples()
{
  return 0;
}
bool FalconClusterLod::live_wants_recut(Scene * /*scene*/)
{
  return false;
}
void FalconClusterLod::live_tag_recut(Scene * /*scene*/, int /*samples*/) {}
bool FalconClusterLod::live_offscreen(const Scene * /*scene*/)
{
  return false;
}
bool FalconClusterLod::heat_count_enabled(const Scene * /*scene*/)
{
  return false;
}
void FalconClusterLod::live_heat_reset(Scene * /*scene*/) {}
int FalconClusterLod::surface_cache_mode()
{
  return 0;
}
size_t FalconClusterLod::surface_cache_fill_coarse(Scene * /*scene*/,
                                                   uint * /*bits*/,
                                                   size_t /*num_triangles*/)
{
  return 0;
}
void FalconClusterLod::save_heat(Scene * /*scene*/) {}
bool FalconClusterLod::heat_light_enabled()
{
  return false;
}
void FalconClusterLod::heat_place(Scene * /*scene*/) {}
int FalconClusterLod::caustic_capacity()
{
  return 0;
}
bool FalconClusterLod::view_enabled()
{
  return false;
}
void FalconClusterLod::view_fill(Scene * /*scene*/, float * /*data*/, size_t /*num_triangles*/) {}

#endif

void FalconClusterLod::view_offsets(Scene *scene)
{
  KernelIntegrator &kintegrator = scene->dscene.data.integrator;
  bool is_color = true;
  auto offset = [&](const char *name) {
    const int o = scene->film->get_aov_offset(scene, name, is_color);
    return (o >= 0 && is_color) ? o : -1;
  };
  kintegrator.falcon_view_cluster = offset("falcon_cluster");
  kintegrator.falcon_view_level = offset("falcon_level");
  kintegrator.falcon_view_heat = offset("falcon_heat");
  kintegrator.falcon_view_bvh = offset("falcon_bvh");
  LOG_INFO << "Falcon view: passes cluster " << kintegrator.falcon_view_cluster << ", level "
           << kintegrator.falcon_view_level << ", heat " << kintegrator.falcon_view_heat
           << ", bvh " << kintegrator.falcon_view_bvh << " (color AOV offsets, -1 absent)";
}

CCL_NAMESPACE_END
