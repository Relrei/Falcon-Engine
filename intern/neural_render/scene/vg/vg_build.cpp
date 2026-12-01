// SPDX-FileCopyrightText: 2026 Falcon Engine
// SPDX-License-Identifier: GPL-2.0-or-later
// (Falcon cycles-cluster: the cluster tree builder of the virtual-geometry project, used in place of an outside path.)
// クラスタの LOD の木(DAG)を作る。
// 段 0: メッシュを 128 三角形ほどのクラスタに分ける。
// 以後: 隣どうしを group_size 個ずつまとめ、まとめた中を境界(他の組と共有する頂点)を固定して半分に減らし、
//       また 128 三角形ずつに分け直す。1 組にまとまるか、減らせなくなるまで繰り返す。
// 誤差: 組の誤差 = 子の誤差の最大 + 減らしの誤差。組の球 = 子の誤差の球を全部囲う球。
//       これで「親の誤差 >= 子の誤差」「親の球 ⊇ 子の球」になり、実行時の選び方が一意になる。
#include "vg_format.h"

#include <meshoptimizer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <thread>
#include <unistd.h>
#include <unordered_map>

namespace vg {

namespace {

constexpr float kRootError = 3.0e38f;

struct Work {
  std::vector<uint32_t> idx;  // このクラスタの三角形(全体の頂点の番号)
  Sphere lod_self{};
  float self_error = 0;
  uint32_t level = 0;
  Sphere lod_parent{};
  float parent_error = kRootError;
};

Sphere to_sphere(const meshopt_Bounds &b) {
  return Sphere{{b.center[0], b.center[1], b.center[2]}, b.radius};
}

// idx(全体の頂点の番号)を 128 三角形ずつのクラスタに分ける
void split(const std::vector<uint32_t> &idx, const std::vector<float> &pos, const BuildOptions &opt,
           std::vector<std::vector<uint32_t>> &out) {
  size_t nv = pos.size() / 3;
  size_t maxm = meshopt_buildMeshletsBound(idx.size(), opt.max_vertices, opt.max_triangles);
  std::vector<meshopt_Meshlet> ms(maxm);
  std::vector<uint32_t> mv(idx.size());
  std::vector<unsigned char> mt(idx.size());
  size_t n = meshopt_buildMeshlets(ms.data(), mv.data(), mt.data(), idx.data(), idx.size(), pos.data(), nv,
                                   12, opt.max_vertices, opt.max_triangles, 0.25f);
  for (size_t i = 0; i < n; i++) {
    const auto &m = ms[i];
    std::vector<uint32_t> c(m.triangle_count * 3);
    for (uint32_t k = 0; k < m.triangle_count * 3; k++) c[k] = mv[m.vertex_offset + mt[m.triangle_offset + k]];
    out.push_back(std::move(c));
  }
}

double tri_area(const float *P, const uint32_t *t) {
  const float *a = P + t[0] * 3, *b = P + t[1] * 3, *c = P + t[2] * 3;
  double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
  double x = e1[1] * e2[2] - e1[2] * e2[1], y = e1[2] * e2[0] - e1[0] * e2[2], z = e1[0] * e2[1] - e1[1] * e2[0];
  return 0.5 * std::sqrt(x * x + y * y + z * z);
}

// 減らした結果の面積が元より小さければ、固定された頂点を含まない部品(葉 1 枚など)を
// 部品の重心を中心に広げて、組の面積を元に戻す。動かす頂点は写しを足す(下の段が同じ頂点を使っているので)。
// 返り値: 広げたことで動いた長さの最大(誤差に足す)
float preserve_area(std::vector<uint32_t> &out, double area_in, std::vector<float> &P, std::vector<float> &N,
                    VertexAttrs &A, std::vector<float> &vscale, const std::vector<unsigned char> &lock, float max_scale,
                    float max_total) {
  double area_out = 0;
  for (size_t t = 0; t < out.size(); t += 3) area_out += tri_area(P.data(), &out[t]);
  if (area_out <= 0 || area_out >= area_in * 0.999) return 0;
  // 部品に分ける(頂点でつながっている物を 1 つに)
  std::unordered_map<uint32_t, uint32_t> local;
  std::vector<uint32_t> verts;
  for (uint32_t v : out)
    if (local.emplace(v, uint32_t(verts.size())).second) verts.push_back(v);
  std::vector<uint32_t> parent(verts.size());
  for (size_t i = 0; i < parent.size(); i++) parent[i] = uint32_t(i);
  auto find = [&](uint32_t x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
  for (size_t t = 0; t < out.size(); t += 3) {
    uint32_t a = find(local[out[t]]), b = find(local[out[t + 1]]), c = find(local[out[t + 2]]);
    parent[b] = a; parent[find(c)] = find(a);
  }
  struct Comp { double area = 0, c[3] = {0, 0, 0}; bool locked = false; float radius = 0; };
  std::unordered_map<uint32_t, Comp> comps;
  for (size_t i = 0; i < verts.size(); i++)
    if (lock[verts[i]]) comps[find(uint32_t(i))].locked = true;
  for (size_t t = 0; t < out.size(); t += 3) {
    Comp &k = comps[find(local[out[t]])];
    double a = tri_area(P.data(), &out[t]);
    k.area += a;
    for (int j = 0; j < 3; j++)
      for (int d = 0; d < 3; d++) k.c[d] += a / 3 * P[out[t + j] * 3 + d];
  }
  double free_area = 0;
  for (auto &[r, k] : comps) if (!k.locked && k.area > 0) free_area += k.area;
  if (free_area <= 0) return 0;
  double need = free_area + (area_in - area_out);
  float s = float(std::min<double>(std::sqrt(need / free_area), max_scale));
  if (s <= 1.0001f) return 0;
  for (auto &[r, k] : comps) if (k.area > 0) for (double &x : k.c) x /= k.area;
  std::vector<uint32_t> moved(verts.size(), UINT32_MAX);
  float max_move = 0;
  for (size_t i = 0; i < verts.size(); i++) {
    Comp &k = comps[find(uint32_t(i))];
    if (k.locked || k.area <= 0) continue;
    uint32_t v = verts[i], nvid = uint32_t(P.size() / 3);
    // 元の大きさからの倍率の合計に上限を付ける(粗い段で葉が巨大にならないように)
    float sc = std::min(s, max_total / vscale[v]);
    if (sc <= 1.0001f) continue;
    float q[3], d2 = 0;
    for (int d = 0; d < 3; d++) {
      float off = P[v * 3 + d] - float(k.c[d]);
      q[d] = float(k.c[d]) + off * sc;
      d2 += off * off;
    }
    max_move = std::max(max_move, std::sqrt(d2) * (sc - 1));
    for (int d = 0; d < 3; d++) P.push_back(q[d]);
    for (int d = 0; d < 3; d++) N.push_back(N[v * 3 + d]);
    A.copy(v);
    vscale.push_back(vscale[v] * sc);
    moved[i] = nvid;
  }
  for (uint32_t &v : out) {
    uint32_t m = moved[local[v]];
    if (m != UINT32_MAX) v = m;
  }
  return max_move;
}

// 減らせない組の代わりの手: 固定された頂点を含まない部品(葉 1 枚など)を、場所が偏らないように 1 つおきに消す。
// 返り値: 消した部品の大きさ(半径)の最大。消せなければ負
float decimate_components(const std::vector<uint32_t> &in, std::vector<uint32_t> &out, const std::vector<float> &P,
                          const std::vector<unsigned char> &lock) {
  std::unordered_map<uint32_t, uint32_t> local;
  std::vector<uint32_t> verts;
  for (uint32_t v : in)
    if (local.emplace(v, uint32_t(verts.size())).second) verts.push_back(v);
  std::vector<uint32_t> parent(verts.size());
  for (size_t i = 0; i < parent.size(); i++) parent[i] = uint32_t(i);
  auto find = [&](uint32_t x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
  for (size_t t = 0; t < in.size(); t += 3) {
    uint32_t a = find(local[in[t]]);
    parent[find(local[in[t + 1]])] = a;
    parent[find(local[in[t + 2]])] = a;
  }
  struct Comp { float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; bool locked = false; bool drop = false; };
  std::unordered_map<uint32_t, Comp> comps;
  for (size_t i = 0; i < verts.size(); i++) {
    Comp &k = comps[find(uint32_t(i))];
    if (lock[verts[i]]) k.locked = true;
    for (int d = 0; d < 3; d++) k.lo[d] = std::min(k.lo[d], P[verts[i] * 3 + d]), k.hi[d] = std::max(k.hi[d], P[verts[i] * 3 + d]);
  }
  // 自由な部品を重心の Morton 順に並べ、1 つおきに消す
  float glo[3] = {1e30f, 1e30f, 1e30f}, ghi[3] = {-1e30f, -1e30f, -1e30f};
  for (auto &[r, k] : comps) for (int d = 0; d < 3; d++) glo[d] = std::min(glo[d], k.lo[d]), ghi[d] = std::max(ghi[d], k.hi[d]);
  std::vector<std::pair<uint64_t, uint32_t>> order;
  for (auto &[r, k] : comps) {
    if (k.locked) continue;
    uint64_t code = 0;
    uint32_t q[3];
    for (int d = 0; d < 3; d++) {
      float c = (k.lo[d] + k.hi[d]) / 2, e = std::max(ghi[d] - glo[d], 1e-12f);
      q[d] = uint32_t(std::clamp((c - glo[d]) / e, 0.0f, 1.0f) * 1023);
    }
    for (int b = 9; b >= 0; b--)
      for (int d = 0; d < 3; d++) code = (code << 1) | ((q[d] >> b) & 1);
    order.push_back({code, r});
  }
  if (order.size() < 2) return -1;
  std::sort(order.begin(), order.end());
  float max_r = 0;
  for (size_t i = 1; i < order.size(); i += 2) {
    Comp &k = comps[order[i].second];
    k.drop = true;
    float d2 = 0;
    for (int d = 0; d < 3; d++) d2 += (k.hi[d] - k.lo[d]) * (k.hi[d] - k.lo[d]);
    max_r = std::max(max_r, 0.5f * std::sqrt(d2));
  }
  out.clear();
  for (size_t t = 0; t < in.size(); t += 3)
    if (!comps[find(local[in[t]])].drop) out.insert(out.end(), &in[t], &in[t] + 3);
  return max_r;
}

double now_s() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

bool read_vgin(const std::string &path, std::vector<float> &pos, std::vector<float> &nrm,
               std::vector<uint32_t> &idx, VertexAttrs *attrs) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  char magic[4];
  uint32_t ver, nv, nt;
  f.read(magic, 4);
  f.read((char *)&ver, 4);
  f.read((char *)&nv, 4);
  f.read((char *)&nt, 4);
  if (std::memcmp(magic, "VGIN", 4) != 0 || (ver != 1 && ver != 2)) return false;
  pos.resize(size_t(nv) * 3);
  nrm.resize(size_t(nv) * 3);
  idx.resize(size_t(nt) * 3);
  f.read((char *)pos.data(), pos.size() * 4);
  f.read((char *)nrm.data(), nrm.size() * 4);
  if (ver == 2) {
    VertexAttrs tmp, &A = attrs ? *attrs : tmp;
    A.uv0.resize(size_t(nv) * 2); A.uv1.resize(size_t(nv) * 2);
    A.col.resize(nv); A.mat.resize(nv); A.inst.resize(nv);
    f.read((char *)A.uv0.data(), A.uv0.size() * 4);
    f.read((char *)A.uv1.data(), A.uv1.size() * 4);
    f.read((char *)A.col.data(), A.col.size() * 4);
    f.read((char *)A.mat.data(), A.mat.size() * 4);
    f.read((char *)A.inst.data(), A.inst.size() * 4);
  }
  f.read((char *)idx.data(), idx.size() * 4);
  return bool(f);
}

Dag build_dag(const std::vector<float> &pos, const std::vector<float> &nrm, const std::vector<uint32_t> &idx,
              const BuildOptions &opt, const VertexAttrs *attrs) {
  Dag dag;
  dag.positions = pos;
  dag.normals = nrm;
  if (attrs) dag.attrs = *attrs;
  const bool has_attrs = !dag.attrs.empty();
  // 同じ位置の頂点の代表(材質の境目と UV の継ぎ目で分かれた頂点を、固定する時に揃えて扱う)
  std::vector<uint32_t> pos_rep;
  std::unordered_map<uint64_t, uint32_t> pos_first;
  auto update_pos_rep = [&](const std::vector<float> &PP) {
    for (size_t v = pos_rep.size(); v < PP.size() / 3; v++) {
      uint32_t b[3];
      std::memcpy(b, &PP[v * 3], 12);
      uint64_t k = (uint64_t(b[0]) * 0x9E3779B97F4A7C15ull) ^ (uint64_t(b[1]) * 0xC2B2AE3D27D4EB4Full) ^ b[2];
      auto it = pos_first.find(k);
      if (it != pos_first.end() && std::memcmp(&PP[it->second * 3], b, 12) == 0) pos_rep.push_back(it->second);
      else { pos_first.emplace(k, uint32_t(v)); pos_rep.push_back(uint32_t(v)); }
    }
  };
  std::vector<float> &P = dag.positions;  // 面積を保つ時に頂点が増える
  size_t nv = pos.size() / 3;
  std::vector<float> vscale(nv, 1.0f);    // 頂点ごとの、元の大きさからの倍率
  {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i < nv; i++)
      for (int k = 0; k < 3; k++) lo[k] = std::min(lo[k], pos[i * 3 + k]), hi[k] = std::max(hi[k], pos[i * 3 + k]);
    dag.extent = std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) +
                           (hi[2] - lo[2]) * (hi[2] - lo[2]));
  }
  double t0 = now_s();

  std::vector<Work> all;  // 全部のクラスタ(段の順)
  std::vector<uint32_t> pending;

  {
    std::vector<std::vector<uint32_t>> parts;
    split(idx, P, opt, parts);
    for (auto &p : parts) {
      Work w;
      w.idx = std::move(p);
      w.lod_self = to_sphere(meshopt_computeClusterBounds(w.idx.data(), w.idx.size(), P.data(), nv, 12));
      w.self_error = 0;
      w.level = 0;
      pending.push_back(uint32_t(all.size()));
      all.push_back(std::move(w));
    }
  }
  if (opt.verbose) std::printf("段 0: クラスタ %zu  (%.2f 秒)\n", pending.size(), now_s() - t0);

  uint32_t level = 0;
  std::vector<uint32_t> simplified;
  while (pending.size() > 1) {
    level++;
    nv = P.size() / 3;
    // 1. 隣どうしをまとめる
    std::vector<uint32_t> cidx, ccount;
    for (uint32_t c : pending) {
      cidx.insert(cidx.end(), all[c].idx.begin(), all[c].idx.end());
      ccount.push_back(uint32_t(all[c].idx.size()));
    }
    std::vector<uint32_t> part(pending.size());
    size_t ngroups = meshopt_partitionClusters(part.data(), cidx.data(), cidx.size(), ccount.data(), pending.size(),
                                               P.data(), nv, 12, opt.group_size);
    std::vector<std::vector<uint32_t>> groups(ngroups);
    for (size_t i = 0; i < pending.size(); i++) groups[part[i]].push_back(pending[i]);

    // 2 つ以上の組が使う頂点に印を付けて固定する(辺を共有せず頂点だけで接する所も守る)
    std::vector<uint32_t> owner(nv, UINT32_MAX);
    std::vector<unsigned char> lock(nv, 0);
    for (size_t gi = 0; gi < groups.size(); gi++)
      for (uint32_t c : groups[gi])
        for (uint32_t v : all[c].idx) {
          if (owner[v] == UINT32_MAX) owner[v] = uint32_t(gi);
          else if (owner[v] != gi) lock[v] = meshopt_SimplifyVertex_Lock;
        }
    if (has_attrs) {
      // 継ぎ目の片方だけ固定されると継ぎ目が開くので、同じ位置の頂点は揃えて固定する
      update_pos_rep(P);
      for (size_t v = 0; v < nv; v++) if (lock[v]) lock[pos_rep[v]] = meshopt_SimplifyVertex_Lock;
      for (size_t v = 0; v < nv; v++) if (lock[pos_rep[v]]) lock[v] = meshopt_SimplifyVertex_Lock;
    }
    // 減らす時に見る属性(法線 3・UV0 2)
    std::vector<float> attr;
    float attr_w[5] = {opt.normal_weight, opt.normal_weight, opt.normal_weight, opt.uv_weight, opt.uv_weight};
    if (has_attrs) {
      attr.resize(nv * 5);
      for (size_t v = 0; v < nv; v++) {
        for (int k = 0; k < 3; k++) attr[v * 5 + k] = dag.normals[v * 3 + k];
        attr[v * 5 + 3] = dag.attrs.uv0[v * 2];
        attr[v * 5 + 4] = dag.attrs.uv0[v * 2 + 1];
      }
    }

    std::vector<uint32_t> next;
    size_t stuck = 0, decimated = 0;
    size_t big_simp = 0, big_dec = 0, big_area = 0;   // 誤差が大きい(extent の 1% 超)組の、誤差の出どころ
    const float big = dag.extent * 0.01f;
    for (auto &g : groups) {
      if (g.empty()) continue;
      std::vector<uint32_t> merged;
      for (uint32_t c : g) merged.insert(merged.end(), all[c].idx.begin(), all[c].idx.end());
      // 2. 境界を固定して半分に減らす(誤差は世界の長さ)
      size_t target = (merged.size() / 3 / 2) * 3;
      simplified.resize(merged.size());
      float err = 0;
      unsigned flags = meshopt_SimplifySparse | meshopt_SimplifyErrorAbsolute;
      if (opt.lock_border) flags |= meshopt_SimplifyLockBorder;
      if (opt.prune) flags |= meshopt_SimplifyPrune;
      auto simplify = [&](float limit) {
        return meshopt_simplifyWithAttributes(simplified.data(), merged.data(), merged.size(), P.data(), nv, 12,
                                              has_attrs ? attr.data() : nullptr, has_attrs ? 20 : 0,
                                              has_attrs ? attr_w : nullptr, has_attrs ? 5 : 0, lock.data(), target,
                                              limit, flags, &err);
      };
      size_t n = 0;
      // 組の大きさ(子の誤差の球を囲う球の半径)
      float gr = 0;
      if (opt.bounded_error > 0 || opt.normal_weight_relative > 0) {
        std::vector<float> cs, rs;
        for (uint32_t c : g) { cs.insert(cs.end(), all[c].lod_self.center, all[c].lod_self.center + 3); rs.push_back(all[c].lod_self.radius); }
        gr = meshopt_computeSphereBounds(cs.data(), g.size(), 12, rs.data(), 4).radius;
      }
      if (opt.normal_weight_relative > 0) {
        // 法線のずれを組の大きさに比べた長さとして数える(2026-11-12・Cycles のソフトウェアの塊)
        const float w = std::max(opt.normal_weight, opt.normal_weight_relative * gr);
        attr_w[0] = attr_w[1] = attr_w[2] = w;
      }
      if (opt.bounded_error > 0) {
        n = simplify(gr * opt.bounded_error);
        if (n > merged.size() * opt.min_reduction) n = simplify(1e30f);
      } else {
        n = simplify(1e30f);
      }
      std::vector<uint32_t> sidx(simplified.begin(), simplified.begin() + n);
      const float err_simp = err;
      float err_dec = 0, err_area = 0;
      if (g.size() > 1 && opt.decimate_components && n > merged.size() * opt.min_reduction) {
        // 簡略化で減らせない(つながっていない小さい部品の集まり)→ 部品を間引く
        std::vector<uint32_t> dec;
        float r = decimate_components(sidx.size() < merged.size() ? sidx : merged, dec, P, lock);
        if (r >= 0 && dec.size() <= merged.size() * opt.min_reduction) {
          sidx.swap(dec);
          n = sidx.size();
          err = std::max(err, r);
          err_dec = r;
          decimated++;
        }
      }
      if (g.size() == 1 || n == 0 || n > merged.size() * opt.min_reduction) {
        // 減らせない組は、ここで根になる(親を持たない)
        stuck += g.size();
        continue;
      }
      // 3. 組の誤差と球(子の誤差の球を全部囲う)
      // 減らしの誤差は 1 つ前の段からの物なので、子の誤差に足す(親 >= 子 も保たれる)
      float child_max = 0;
      std::vector<float> centers, radii;
      for (uint32_t c : g) {
        child_max = std::max(child_max, all[c].self_error);
        centers.insert(centers.end(), all[c].lod_self.center, all[c].lod_self.center + 3);
        radii.push_back(all[c].lod_self.radius);
      }
      if (opt.preserve_area) {
        double area_in = 0;
        for (size_t t = 0; t < merged.size(); t += 3) area_in += tri_area(P.data(), &merged[t]);
        err_area = preserve_area(sidx, area_in, P, dag.normals, dag.attrs, vscale, lock, opt.max_area_scale,
                                 opt.max_total_scale);
        err = std::max(err, err_area);
      }
      float gerr = opt.error_max ? std::max(child_max, err) : child_max + err;
      if (err > big) {
        if (err == err_simp) big_simp++;
        else if (err == err_dec) big_dec++;
        else if (err == err_area) big_area++;
      }
      Sphere gs = to_sphere(meshopt_computeSphereBounds(centers.data(), g.size(), 12, radii.data(), 4));
      for (uint32_t c : g) {
        all[c].lod_parent = gs;
        all[c].parent_error = gerr;
      }
      // 4. 分け直す
      std::vector<std::vector<uint32_t>> parts;
      split(sidx, P, opt, parts);
      for (auto &p : parts) {
        Work w;
        w.idx = std::move(p);
        w.lod_self = gs;
        w.self_error = gerr;
        w.level = level;
        next.push_back(uint32_t(all.size()));
        all.push_back(std::move(w));
      }
    }
    if (opt.verbose)
      std::printf("段 %u: 組 %zu → クラスタ %zu(減らせず根になった %zu・部品を間引いた組 %zu・誤差が大きい組: 簡略化 %zu 間引き %zu 面積 %zu)  (%.2f 秒)\n", level,
                  ngroups, next.size(), stuck, decimated, big_simp, big_dec, big_area, now_s() - t0);
    if (next.empty()) break;
    pending.swap(next);
  }

  // GPU 向けの形へ
  nv = P.size() / 3;
  dag.clusters.reserve(all.size());
  for (auto &w : all) {
    Cluster c{};
    meshopt_Bounds b = meshopt_computeClusterBounds(w.idx.data(), w.idx.size(), P.data(), nv, 12);
    c.bounds = to_sphere(b);
    c.lod_self = w.lod_self;
    c.lod_parent = w.parent_error >= kRootError ? w.lod_self : w.lod_parent;
    c.self_error = w.self_error;
    c.parent_error = w.parent_error;
    c.index_offset = uint32_t(dag.indices.size());
    c.triangle_count = uint32_t(w.idx.size() / 3);
    for (int k = 0; k < 3; k++) c.cone_axis[k] = b.cone_axis_s8[k];
    c.cone_cutoff = b.cone_cutoff_s8;
    c.level = w.level;
    dag.indices.insert(dag.indices.end(), w.idx.begin(), w.idx.end());
    if (dag.levels.size() <= w.level) dag.levels.resize(w.level + 1);
    auto &ls = dag.levels[w.level];
    ls.clusters++;
    ls.triangles += c.triangle_count;
    ls.max_error = std::max(ls.max_error, c.self_error);
    dag.clusters.push_back(c);
  }
  if (opt.verbose) std::printf("できた: クラスタ %zu・三角形(全段) %zu  (%.2f 秒)\n", dag.clusters.size(),
                               dag.indices.size() / 3, now_s() - t0);
  return dag;
}

bool write_dag(const std::string &path, const Dag &dag) {
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  const bool v2 = !dag.attrs.empty();
  uint32_t h[8] = {0x47414456u /* "VDAG" */, v2 ? 2u : 1u, uint32_t(dag.positions.size() / 3), uint32_t(dag.indices.size()),
                   uint32_t(dag.clusters.size()), uint32_t(dag.levels.size()), 0, 0};
  f.write((const char *)h, sizeof(h));
  f.write((const char *)&dag.extent, 4);
  f.write((const char *)dag.positions.data(), dag.positions.size() * 4);
  f.write((const char *)dag.normals.data(), dag.normals.size() * 4);
  if (v2) {
    const VertexAttrs &A = dag.attrs;
    f.write((const char *)A.uv0.data(), A.uv0.size() * 4);
    f.write((const char *)A.uv1.data(), A.uv1.size() * 4);
    f.write((const char *)A.col.data(), A.col.size() * 4);
    f.write((const char *)A.mat.data(), A.mat.size() * 4);
    f.write((const char *)A.inst.data(), A.inst.size() * 4);
  }
  f.write((const char *)dag.indices.data(), dag.indices.size() * 4);
  f.write((const char *)dag.clusters.data(), dag.clusters.size() * sizeof(Cluster));
  f.write((const char *)dag.levels.data(), dag.levels.size() * sizeof(LevelStat));
  return bool(f);
}

bool read_dag(const std::string &path, Dag &dag) {
  const int fd = open(path.c_str(), O_RDONLY);
  if (fd < 0) return false;
  auto p_read = [&](void *dst, size_t bytes, off_t off) {
    uint8_t *p = (uint8_t *)dst;
    size_t rem = bytes;
    while (rem > 0) {
      ssize_t r = pread(fd, p, std::min<size_t>(rem, 1u << 28), off);
      if (r <= 0) return false;
      p += r; off += r; rem -= size_t(r);
    }
    return true;
  };
  uint32_t h[8];
  if (!p_read(h, sizeof(h), 0) || h[0] != 0x47414456u || (h[1] != 1 && h[1] != 2)) { close(fd); return false; }
  if (!p_read(&dag.extent, 4, sizeof(h))) { close(fd); return false; }
  off_t cur = sizeof(h) + 4;
  struct Span { std::function<void *()> alloc; size_t bytes; off_t off; };
  std::vector<Span> spans;
  auto add = [&](std::function<void *()> fn, size_t bytes) {
    spans.push_back({std::move(fn), bytes, cur});
    cur += off_t(bytes);
  };
  const size_t nv = h[2];
  add([&] { dag.positions.resize(nv * 3); return dag.positions.data(); }, nv * 3 * 4);
  add([&] { dag.normals.resize(nv * 3); return dag.normals.data(); }, nv * 3 * 4);
  if (h[1] == 2) {
    VertexAttrs &A = dag.attrs;
    add([&] { A.uv0.resize(nv * 2); return A.uv0.data(); }, nv * 2 * 4);
    add([&] { A.uv1.resize(nv * 2); return A.uv1.data(); }, nv * 2 * 4);
    add([&] { A.col.resize(nv); return A.col.data(); }, nv * 4);
    add([&] { A.mat.resize(nv); return A.mat.data(); }, nv * 4);
    add([&] { A.inst.resize(nv); return A.inst.data(); }, nv * 4);
  }
  add([&] { dag.indices.resize(h[3]); return dag.indices.data(); }, size_t(h[3]) * 4);
  add([&] { dag.clusters.resize(h[4]); return dag.clusters.data(); }, size_t(h[4]) * sizeof(Cluster));
  add([&] { dag.levels.resize(h[5]); return dag.levels.data(); }, size_t(h[5]) * sizeof(LevelStat));
  bool ok = true;
  std::vector<std::thread> ths;
  for (auto &s : spans) {
    ths.emplace_back([&, sp = &s]() {
      void *dst = sp->alloc();
      if (!p_read(dst, sp->bytes, sp->off)) ok = false;
    });
  }
  for (auto &t : ths) t.join();
  close(fd);
  return ok;
}

}  // namespace vg
