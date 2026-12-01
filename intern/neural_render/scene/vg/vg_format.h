// SPDX-FileCopyrightText: 2026 Falcon Engine
// SPDX-License-Identifier: GPL-2.0-or-later
// (Falcon cycles-cluster: the cluster tree builder of the virtual-geometry project, used in place of an outside path.)
// 仮想ジオメトリの前処理の結果(クラスタの LOD の木)の形。
// どの段のクラスタも、同じ頂点の配列を指す(減らしは元の頂点の上で辺を潰すだけなので)。
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace vg {

struct Sphere {
  float center[3];
  float radius;
};

// GPU にそのまま載せる 1 クラスタ分(std430 で 80 バイト)。
struct Cluster {
  Sphere bounds;          // 視錐台で捨てる時の囲い
  Sphere lod_self;        // 自分の誤差の球(段 0 は自分の囲い)
  Sphere lod_parent;      // 親(自分を置き換える粗い組)の誤差の球
  float self_error;       // 自分の誤差(世界の長さ)。段 0 は 0
  float parent_error;     // 親の誤差。根は大きな値(置き換えない)
  uint32_t index_offset;  // 番号の配列の中の始まり(三角形の番号 × 3)
  uint32_t triangle_count;
  // 法線の円錐(裏向きで捨てる): 軸 xyz は s8、cutoff は s8。円錐が使えない時 cutoff = 127
  int8_t cone_axis[3];
  int8_t cone_cutoff;
  uint32_t level;
  uint32_t pad[2];
};
static_assert(sizeof(Cluster) == 80, "Cluster の大きさ");

struct LevelStat {
  uint32_t clusters = 0;
  uint64_t triangles = 0;
  float max_error = 0;
};

// 材質の対応のための頂点の属性(版 2 の .vgin から。無い時は全部空)。
// 頂点は材質の境目と UV の継ぎ目で分かれているので、三角形の材質と写しは 1 つ目の頂点の物でよい。
struct VertexAttrs {
  std::vector<float> uv0, uv1;     // 2 つずつ
  std::vector<uint32_t> col;       // RGBA8(線形)
  std::vector<uint32_t> mat;       // 場面の材質の番号(.json の materials)
  std::vector<uint32_t> inst;      // 写しの番号(.json の instances)
  bool empty() const { return mat.empty(); }
  // 頂点 v の属性を末尾に写す(面積を保つ時に頂点の写しを足すため)
  void copy(uint32_t v) {
    if (empty()) return;
    uv0.push_back(uv0[v * 2]); uv0.push_back(uv0[v * 2 + 1]);
    uv1.push_back(uv1[v * 2]); uv1.push_back(uv1[v * 2 + 1]);
    col.push_back(col[v]); mat.push_back(mat[v]); inst.push_back(inst[v]);
  }
};

struct Dag {
  std::vector<float> positions;  // xyz
  std::vector<float> normals;    // xyz
  VertexAttrs attrs;             // 版 2 の時だけ
  std::vector<uint32_t> indices; // 全部の段のクラスタの三角形
  std::vector<Cluster> clusters;
  std::vector<LevelStat> levels;
  float extent = 0;               // 囲いの箱の対角の長さ
};

struct BuildOptions {
  uint32_t max_triangles = 128;
  uint32_t max_vertices = 255;
  uint32_t group_size = 8;        // まとめるクラスタの数
  float min_reduction = 0.85f;    // 減らした後がこれより多ければ減らせなかったとみなす
  bool lock_border = false;       // 開いた縁を全部固定する(葉の板の輪郭も固定されて減らせなくなる)
  bool prune = false;             // meshoptimizer の Prune(小さい部品を消す。一度に消し過ぎることがある)
  bool decimate_components = true;// 簡略化で減らせない組は、部品(葉 1 枚など)を 1 つおきに間引く
  bool preserve_area = true;      // 消した・縮んだ分の面積を、残った部品を広げて保つ
  float max_area_scale = 2.0f;    // 1 段で広げる倍率(長さ)の上限
  float max_total_scale = 3.0f;   // 元の大きさからの倍率(長さ)の上限
  // 減らす時に見る属性の重み(版 2 の時だけ)。誤差は世界の長さなので、法線・UV のずれをこの重みで長さとして足す
  float normal_weight = 0.02f;
  float uv_weight = 0.02f;
  // >0: 法線の重みを「組の大きさ(半径)× これ」にする(normal_weight より小さくはしない)。0 なら今まで通り。
  // 大きい形ほど法線のずれを厳しく見る(つやのある面の映り込みが粗い段で崩れるのを抑える)。2026-11-12 Cycles のソフトウェアの塊で足した
  float normal_weight_relative = 0.0f;
  // 挙動の調整
  float bounded_error = 0.05f;    // >0: まず「組の大きさ × これ」を誤差の上限にして減らし、15% 以上減れば採る(大きい形を無理に潰さない)
  bool error_max = false;         // 組の誤差 = max(子の誤差, 減らしの誤差)(デフォルトは足す。足す方が元からのずれの上限として正しい)
  bool verbose = true;
};

bool read_vgin(const std::string &path, std::vector<float> &pos, std::vector<float> &nrm,
               std::vector<uint32_t> &idx, VertexAttrs *attrs = nullptr);
Dag build_dag(const std::vector<float> &pos, const std::vector<float> &nrm,
              const std::vector<uint32_t> &idx, const BuildOptions &opt, const VertexAttrs *attrs = nullptr);
bool write_dag(const std::string &path, const Dag &dag);
bool read_dag(const std::string &path, Dag &dag);

}  // namespace vg
