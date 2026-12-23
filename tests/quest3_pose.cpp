// Keep the standalone test outside the Vulkan layer's recursive source glob.
#include "../alvr/vulkan_layer/util/pose.cpp"
#include <cassert>
#include <limits>

int main()
{
#if defined(__x86_64__)
  unsigned char call[] = {
    0xe8, 0x79, 0x71, 0xec, 0xff, 0x49, 0x8b, 0x47, 0x48, 0x80, 0x78, 0x2a, 0x00
  };
  assert(matches_render_call(0x2a9767, call));
  assert(!matches_render_call(0x2a93c7, call));
  assert(!matches_render_call(0x2a9768, call));
  call[1] = 0xb9;
  call[2] = 0x73;
  assert(matches_render_call(0x2a93c7, call));
  call[12] ^= 1;
  assert(!matches_render_call(0x2a93c7, call));
#endif

  TrackedDevicePose_t pose{};
  for (int i = 0; i < 3; ++i)
    pose.mDeviceToAbsoluteTracking.m[i][i] = 1;
  pose.bPoseIsValid = pose.bDeviceIsConnected = 1;
  pose.eTrackingResult = 200;
  assert(check_pose(pose));
  auto bad = pose;
  bad.bDeviceIsConnected = 0;
  assert(!check_pose(bad));
  bad = pose;
  bad.eTrackingResult = 100;
  assert(!check_pose(bad));
  bad = pose;
  bad.mDeviceToAbsoluteTracking.m[1][1] = 2;
  assert(!check_pose(bad));
  bad = pose;
  bad.mDeviceToAbsoluteTracking.m[0][3] = std::numeric_limits<float>::quiet_NaN();
  assert(!check_pose(bad));

  TrackedDevicePose_t frame[] = {bad, pose, pose};
  frame[2].mDeviceToAbsoluteTracking.m[0][3] = 7;
  auto start = reinterpret_cast<uintptr_t>(frame);
  TrackedDevicePose_t result{};
  assert(!scan_frame(start, start + 2 * sizeof(pose) - 1, result));
  assert(!scan_frame(start, start - 1, result));
  assert(!scan_frame(start, start + 1024 * 1024 + 1, result));
  assert(scan_frame(start, start + sizeof(frame), result));
  frame[1].bPoseIsValid = 0;
  assert(result.bPoseIsValid && result.mDeviceToAbsoluteTracking.m[0][3] == 0);
  assert(!find_pose_in_call_stack().bPoseIsValid);
}
