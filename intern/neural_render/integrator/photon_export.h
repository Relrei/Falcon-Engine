/* SPDX-FileCopyrightText: 2026 Falcon Engine
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Raw photon map binary exporter (.fphm + .json) for transferring Falcon bidirectional /
 * Photon GI maps (including 40M+ multi-pass streamed photon clouds) into Unity. */

#pragma once

#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "util/log.h"
#include "util/types_float4.h"

CCL_NAMESPACE_BEGIN

struct FalconPhotonFileHeader {
  char magic[8];          /* "FPHM0001" */
  uint32_t version;       /* 1 */
  uint32_t flags;         /* bit0: bake_gi, bit1: caustics_only */
  uint64_t photon_count;  /* total photons stored in file */
  uint64_t total_paths;   /* total light paths emitted across all passes */
  float radius;           /* recommended gather radius */
  float inv_paths;        /* found / stored / total_paths */
  float bbox_min[3];      /* world bbox min (Blender coords) */
  float bbox_max[3];      /* world bbox max (Blender coords) */
  uint32_t grid_size;     /* 0 (raw photons; consumer builds grid/vis) */
  uint32_t stride_bytes;  /* 48 (3 * float4 per photon) */
  uint32_t pass_count;    /* number of passes accumulated */
  uint32_t reserved[13];  /* zero-initialized */
};

static_assert(sizeof(FalconPhotonFileHeader) == 128, "FalconPhotonFileHeader must be 128 bytes");

inline bool falcon_photon_export_enabled(std::string &out_path, bool &out_append)
{
  const char *env_path = std::getenv("FALCON_PHOTON_EXPORT_PATH");
  if (env_path == nullptr || env_path[0] == '\0') {
    return false;
  }
  out_path = env_path;
  const char *env_append = std::getenv("FALCON_PHOTON_EXPORT_APPEND");
  out_append = (env_append != nullptr && std::strcmp(env_append, "1") == 0);
  return true;
}

inline bool falcon_photon_export_write(const std::string &path,
                                       const bool append,
                                       const float4 *photons_data,
                                       const int count,
                                       const size_t found,
                                       const size_t paths,
                                       const float radius,
                                       const bool is_bake_gi)
{
  if (photons_data == nullptr || count <= 0) {
    return false;
  }

  float bmin[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
  float bmax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
  double sum_r = 0.0, sum_g = 0.0, sum_b = 0.0;
  for (int i = 0; i < count; i++) {
    const float4 p = photons_data[size_t(3) * i];
    const float4 q = photons_data[size_t(3) * i + 2];
    if (p.x < bmin[0]) bmin[0] = p.x;
    if (p.y < bmin[1]) bmin[1] = p.y;
    if (p.z < bmin[2]) bmin[2] = p.z;
    if (p.x > bmax[0]) bmax[0] = p.x;
    if (p.y > bmax[1]) bmax[1] = p.y;
    if (p.z > bmax[2]) bmax[2] = p.z;
    sum_r += double(q.x);
    sum_g += double(q.y);
    sum_b += double(q.z);
  }

  FalconPhotonFileHeader hdr;
  std::memset(&hdr, 0, sizeof(hdr));
  std::memcpy(hdr.magic, "FPHM0001", 8);
  hdr.version = 1;
  hdr.flags = is_bake_gi ? 1u : 2u;
  hdr.photon_count = uint64_t(count);
  hdr.total_paths = uint64_t(paths);
  hdr.radius = radius;
  hdr.inv_paths = (count > 0 && paths > 0) ? float(double(found) / double(count) / double(paths)) :
                                             0.0f;
  for (int a = 0; a < 3; a++) {
    hdr.bbox_min[a] = bmin[a];
    hdr.bbox_max[a] = bmax[a];
  }
  hdr.grid_size = 0;
  hdr.stride_bytes = 48u;
  hdr.pass_count = 1u;

  FILE *fp = nullptr;
  bool did_append = false;
  if (append) {
    fp = std::fopen(path.c_str(), "r+b");
    if (fp != nullptr) {
      FalconPhotonFileHeader prev;
      if (std::fread(&prev, sizeof(prev), 1, fp) == 1 &&
          std::memcmp(prev.magic, "FPHM0001", 8) == 0 && prev.version == 1)
      {
        const double prev_found_est = double(prev.inv_paths) * double(prev.photon_count) *
                                      double(prev.total_paths);
        hdr.photon_count = prev.photon_count + uint64_t(count);
        hdr.total_paths = prev.total_paths + uint64_t(paths);
        hdr.pass_count = prev.pass_count + 1u;
        hdr.flags |= prev.flags;
        hdr.radius = (prev.radius > 0.0f && radius > 0.0f) ?
                         ((prev.radius * float(prev.pass_count) + radius) /
                          float(hdr.pass_count)) :
                         (radius > 0.0f ? radius : prev.radius);
        hdr.inv_paths = (hdr.photon_count > 0 && hdr.total_paths > 0) ?
                            float((prev_found_est + double(found)) / double(hdr.photon_count) /
                                  double(hdr.total_paths)) :
                            0.0f;
        for (int a = 0; a < 3; a++) {
          if (prev.bbox_min[a] < hdr.bbox_min[a]) hdr.bbox_min[a] = prev.bbox_min[a];
          if (prev.bbox_max[a] > hdr.bbox_max[a]) hdr.bbox_max[a] = prev.bbox_max[a];
        }
        std::fseek(fp, 0, SEEK_END);
        did_append = true;
      }
      else {
        std::fclose(fp);
        fp = nullptr;
      }
    }
  }

  if (fp == nullptr) {
    fp = std::fopen(path.c_str(), "wb");
    if (fp == nullptr) {
      LOG_ERROR << "Falcon photon export: failed to open " << path;
      return false;
    }
    if (std::fwrite(&hdr, sizeof(hdr), 1, fp) != 1) {
      std::fclose(fp);
      return false;
    }
  }

  /* Write in 16 MB chunks (~349,525 photons per chunk) to avoid huge single fwrite calls. */
  constexpr size_t CHUNK_PHOTONS = 327680;
  size_t remaining = size_t(count);
  size_t offset_photons = 0;
  while (remaining > 0) {
    const size_t n = (remaining < CHUNK_PHOTONS) ? remaining : CHUNK_PHOTONS;
    if (std::fwrite(photons_data + offset_photons * 3, 48, n, fp) != n) {
      LOG_ERROR << "Falcon photon export: write error at photon " << offset_photons;
      std::fclose(fp);
      return false;
    }
    offset_photons += n;
    remaining -= n;
  }

  if (did_append) {
    std::fseek(fp, 0, SEEK_SET);
    std::fwrite(&hdr, sizeof(hdr), 1, fp);
  }
  std::fclose(fp);

  /* Write companion JSON metadata for Unity importer & inspection. */
  const std::string json_path = path + ".json";
  FILE *jfp = std::fopen(json_path.c_str(), "w");
  if (jfp != nullptr) {
    std::fprintf(
        jfp,
        "{\n"
        "  \"format\": \"FPHM0001\",\n"
        "  \"version\": %u,\n"
        "  \"flags\": %u,\n"
        "  \"mode\": \"%s\",\n"
        "  \"photon_count\": %llu,\n"
        "  \"total_paths\": %llu,\n"
        "  \"pass_count\": %u,\n"
        "  \"stride_bytes\": %u,\n"
        "  \"file_bytes\": %llu,\n"
        "  \"radius\": %.8g,\n"
        "  \"inv_paths\": %.10g,\n"
        "  \"coord_system\": \"blender_right_handed_z_up\",\n"
        "  \"unity_axis_transform\": \"(-x, z, -y)\",\n"
        "  \"bbox_min\": [%.6f, %.6f, %.6f],\n"
        "  \"bbox_max\": [%.6f, %.6f, %.6f],\n"
        "  \"last_pass_photons\": %d,\n"
        "  \"last_pass_mean_rgb\": [%.6g, %.6g, %.6g]\n"
        "}\n",
        hdr.version,
        hdr.flags,
        (hdr.flags & 1u) ? "photon_gi" : "caustics",
        (unsigned long long)hdr.photon_count,
        (unsigned long long)hdr.total_paths,
        hdr.pass_count,
        hdr.stride_bytes,
        (unsigned long long)(sizeof(hdr) + hdr.photon_count * 48ull),
        hdr.radius,
        hdr.inv_paths,
        hdr.bbox_min[0],
        hdr.bbox_min[1],
        hdr.bbox_min[2],
        hdr.bbox_max[0],
        hdr.bbox_max[1],
        hdr.bbox_max[2],
        count,
        sum_r / double(count),
        sum_g / double(count),
        sum_b / double(count));
    std::fclose(jfp);
  }

  LOG_INFO << "Falcon photon export: wrote " << count << " photons (total " << hdr.photon_count
           << ", passes " << hdr.pass_count << ") to " << path;
  return true;
}

CCL_NAMESPACE_END
