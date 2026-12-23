#include "pose.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>

#define UNW_LOCAL_ONLY
#include <libunwind.h>

namespace {

// Stripped Linux SteamVR builds lack the CRenderThread symbols. Require both
// the image-relative return address and the instructions around the call.
bool matches_render_call(uintptr_t offset, const unsigned char *call)
{
#if defined(__x86_64__)
  constexpr unsigned char steamvr_2_19_6[] = {
    0xe8, 0xb9, 0x73, 0xec, 0xff, 0x49, 0x8b, 0x47, 0x48, 0x80, 0x78, 0x2a, 0x00
  };
  constexpr unsigned char steamvr_2_19_7[] = {
    0xe8, 0x79, 0x71, 0xec, 0xff, 0x49, 0x8b, 0x47, 0x48, 0x80, 0x78, 0x2a, 0x00
  };
  if (offset == 0x2a93c7)
    return std::memcmp(call, steamvr_2_19_6, sizeof(steamvr_2_19_6)) == 0;
  if (offset == 0x2a9767)
    return std::memcmp(call, steamvr_2_19_7, sizeof(steamvr_2_19_7)) == 0;
#endif
  return false;
}

bool is_render_frame(unw_cursor_t &cursor, uintptr_t ip)
{
  Dl_info info{};
  if (dladdr(reinterpret_cast<void *>(ip), &info) && info.dli_fname && info.dli_fbase) {
    const char *slash = std::strrchr(info.dli_fname, '/');
    const char *name = slash ? slash + 1 : info.dli_fname;
    const auto base = reinterpret_cast<uintptr_t>(info.dli_fbase);
    if ((std::strcmp(name, "vrcompositor") == 0 || std::strcmp(name, "vrcompositor.real") == 0)
        && ip >= base + 5
        && matches_render_call(ip - base, reinterpret_cast<const unsigned char *>(ip - 5)))
      return true;
  }

  // Retain upstream support for compositors with symbols.
  char name[1024];
  unw_word_t offset;
  return unw_get_proc_name(&cursor, name, sizeof(name), &offset) == 0
      && (std::strcmp(name, "_ZN13CRenderThread11UpdateAsyncEv") == 0
          || std::strcmp(name, "_ZN13CRenderThread6UpdateEv") == 0);
}

bool check_pose(const TrackedDevicePose_t &pose)
{
  if (pose.bPoseIsValid != 1 || pose.bDeviceIsConnected != 1 || pose.eTrackingResult != 200)
    return false;

  const auto &m = pose.mDeviceToAbsoluteTracking.m;
  for (const auto &row : m)
    for (float value : row)
      if (!std::isfinite(value))
        return false;

  // Rotation rows must form an orthonormal basis.
  for (int i = 0; i < 3; ++i) {
    for (int j = i; j < 3; ++j) {
      float dot = 0;
      for (int k = 0; k < 3; ++k)
        dot += m[i][k] * m[j][k];
      if (!std::isfinite(dot) || std::abs(dot - (i == j)) > 0.1f)
        return false;
    }
  }
  return true;
}

bool scan_frame(uintptr_t start, uintptr_t end, TrackedDevicePose_t &result)
{
  if (!start || end <= start || end - start > 1024 * 1024)
    return false;

  for (uintptr_t addr = start; end - addr >= sizeof(result); addr += 4) {
    TrackedDevicePose_t candidate;
    std::memcpy(&candidate, reinterpret_cast<const void *>(addr), sizeof(candidate));
    if (check_pose(candidate)) {
      result = candidate;
      return true;
    }
  }
  return false;
}

} // namespace

const TrackedDevicePose_t &find_pose_in_call_stack()
{
  // Never retain an address in a render thread's stack across presents.
  static thread_local TrackedDevicePose_t result;
  static const TrackedDevicePose_t missing{};
  unw_context_t ctx;
  unw_cursor_t cursor;
  if (unw_getcontext(&ctx) < 0 || unw_init_local(&cursor, &ctx) < 0)
    return missing;

  while (unw_step(&cursor) > 0) {
    unw_word_t ip, start, end;
    if (unw_get_reg(&cursor, UNW_REG_IP, &ip) < 0 || !is_render_frame(cursor, ip))
      continue;
    if (unw_get_reg(&cursor, UNW_REG_SP, &start) == 0 && unw_step(&cursor) > 0
        && unw_get_reg(&cursor, UNW_REG_SP, &end) == 0 && scan_frame(start, end, result))
      return result;
    break;
  }
  return missing;
}
