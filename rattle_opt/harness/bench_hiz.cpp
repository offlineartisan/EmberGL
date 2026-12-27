//============================================================================
// Benchmark for EmberGL Hi-Z occlusion culling (reverse-Z hizmode_min and
// standard hizmode_max) using graphics_device_mem.
//============================================================================

#include "egl_device.h"
#include "egl_shaders.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

EGL_USING_NAMESPACE

namespace
{
  inline void zero_raw(void *p, size_t n) { std::memset(p, 0, n); }

  struct bench_psc_base: rasterizer_psc_base
  {
    enum {rt0_fmt=pixfmt_r8g8b8a8};
    enum {tbfc_mode=rstate_tbfc_none};
    enum {bci_mode=rstate_bcimode_noperspective};
    enum {vertex_cache=false};
  };

  template<e_depth_format DepthFmt, e_rstate_depth_func DepthFunc>
  struct bench_quad_psc: bench_psc_base
  {
    enum {depth_format=DepthFmt};
    enum {depth_func=DepthFunc};
    enum {depth_write=true};
    enum {hiz_test=true};
    enum {hiz_update=true};

    float x0, y0, x1, y1, z;
    uint32_t color;
    mutable uint64_t *tform_counter;

    bench_quad_psc() : x0(0), y0(0), x1(1), y1(1), z(0.5f), color(0), tform_counter(0) {}
    bench_quad_psc(float x0_, float y0_, float x1_, float y1_, float z_, uint32_t col_, uint64_t *cnt_=0)
      : x0(x0_), y0(y0_), x1(x1_), y1(y1_), z(z_), color(col_), tform_counter(cnt_) {}

    EGL_INLINE rasterizer_local_cluster_index_t num_clusters() const {return 1;}
    EGL_INLINE const void *cluster(rasterizer_local_cluster_index_t) const {return 0;}
    EGL_INLINE uint8_t num_cluster_vertices(const void*) const {return 4;}
    EGL_INLINE uint8_t num_cluster_triangles(const void*) const {return 2;}

    EGL_INLINE void bin_cluster(rasterizer_tiling &tiling_, const pso_state&, rasterizer_dispatch_index_t dispatch_idx_, rasterizer_local_cluster_index_t) const
    {
      tiling_.add_cluster(vec3f(x0, y0, z), vec3f(x1, y1, z), dispatch_idx_, 0);
    }

    EGL_INLINE void tform_cluster(ptv_fmt *ptvs_, const pso_state&, const void*) const
    {
      if(tform_counter)
        ++(*tform_counter);
      float nx0=2.0f*x0-1.0f;
      float nx1=2.0f*x1-1.0f;
      float ny0=1.0f-2.0f*y0;
      float ny1=1.0f-2.0f*y1;
      ptvs_[0].pos=vec4f(nx0, ny0, z, 1.0f);
      ptvs_[1].pos=vec4f(nx1, ny0, z, 1.0f);
      ptvs_[2].pos=vec4f(nx1, ny1, z, 1.0f);
      ptvs_[3].pos=vec4f(nx0, ny1, z, 1.0f);
    }

    EGL_INLINE void setup_primitive(const void*, uint8_t prim_idx_, uint8_t vidx_[3]) const
    {
      if(prim_idx_==0) { vidx_[0]=0; vidx_[1]=1; vidx_[2]=2; }
      else             { vidx_[0]=0; vidx_[1]=2; vidx_[2]=3; }
    }

    template<class PSC>
    EGL_INLINE void shade_pixel(rasterizer_pixel_out<PSC> &psout_, const pso_state&, const ptv_fmt&, const ptv_fmt&, const ptv_fmt&, const vec3f&, uint8_t) const
    {
      pixel<pixfmt_r8g8b8a8> px;
      px.v=color;
      psout_.export_rt0(px);
    }
  };

  template<e_depth_format DepthFmt>
  struct bench_mem_cfg: rasterizer_memory_cfg_base
  {
    enum {depth_format=DepthFmt};
    enum {depth_hiz=true};
    enum {rt0_fmt=pixfmt_r8g8b8a8};
    enum {tile_width=64, tile_height=64};
    enum {max_dispatches=64};
    enum {max_clusters=256};
    enum {max_cluster_strips=256};
  };

  template<e_depth_format DepthFmt, e_rstate_depth_func DepthFunc>
  void run_scene_bench(const char *label, e_clear_depth clear_d, float occ_z, float hid_z, int num_occluded)
  {
    typedef graphics_device_mem<pixfmt_r8g8b8a8, 256, 256> dev_t;
    static pixel<pixfmt_r8g8b8a8> fb[256*256];
    static rasterizer_memory<dev_t, bench_mem_cfg<DepthFmt> > mem;
    zero_raw(fb, sizeof(fb));
    zero_raw(&mem, sizeof(mem));

    dev_t dev;
    dev.init(fb);
    mem.init(dev);
    dev.clear_depth(clear_d);

    const int warmup=5;
    const int rounds=30;
    const int frames_per_round=10;
    std::vector<double> times_us;
    times_us.reserve(rounds);
    uint64_t total_hidden_tforms=0;

    for(int r=0; r<warmup+rounds; ++r)
    {
      uint64_t round_hidden_tforms=0;
      auto t0=std::chrono::steady_clock::now();
      for(int f=0; f<frames_per_round; ++f)
      {
        dev.dispatch_pso(bench_quad_psc<DepthFmt, DepthFunc>(0.0f, 0.0f, 1.0f, 1.0f, occ_z, 0xff804020u));
        for(int k=0; k<num_occluded; ++k)
          dev.dispatch_pso(bench_quad_psc<DepthFmt, DepthFunc>(0.05f, 0.05f, 0.95f, 0.95f, hid_z, 0xff102030u+uint32_t(k), &round_hidden_tforms));
        dev.commit();
      }
      auto t1=std::chrono::steady_clock::now();
      double us=std::chrono::duration<double, std::micro>(t1-t0).count()/double(frames_per_round);
      if(r>=warmup)
      {
        times_us.push_back(us);
        total_hidden_tforms=round_hidden_tforms/uint64_t(frames_per_round);
      }
    }
    std::sort(times_us.begin(), times_us.end());
    double med=times_us[times_us.size()/2];
    double p10=times_us[times_us.size()/10];
    double p90=times_us[(times_us.size()*9)/10];
    uint64_t checksum=0;
    for(size_t i=0; i<256*256; ++i)
      checksum=checksum*1315423911ULL+fb[i].v;
    std::printf("%-30s median=%8.2f us (p10=%8.2f, p90=%8.2f) hidden_tforms/frame=%3llu cksum=%016llx\n",
      label, med, p10, p90, (unsigned long long)total_hidden_tforms, (unsigned long long)checksum);
  }
}

int main()
{
  run_scene_bench<depthfmt_uint8,   rstate_depthfunc_greater_equal>("revZ_uint8_32occluded",   cleardepth_min, 0.80f, 0.20f, 32);
  run_scene_bench<depthfmt_uint16,  rstate_depthfunc_greater_equal>("revZ_uint16_32occluded",  cleardepth_min, 0.80f, 0.20f, 32);
  run_scene_bench<depthfmt_float32, rstate_depthfunc_greater_equal>("revZ_float32_32occluded", cleardepth_min, 0.80f, 0.20f, 32);
  run_scene_bench<depthfmt_uint16,  rstate_depthfunc_less_equal>   ("stdZ_uint16_32occluded",  cleardepth_max, 0.20f, 0.80f, 32);
  return 0;
}
