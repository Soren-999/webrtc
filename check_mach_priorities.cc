#include <mach/mach.h>
#include <mach/thread_info.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <sched.h>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

enum class ThreadPriority {
  kLow = 0,
  kNormal,
  kHigh,
  kVideo,
  kAudio,
  kRealtime,
};

std::string PriorityToString(ThreadPriority p) {
  switch (p) {
    case ThreadPriority::kLow:
      return "kLow";
    case ThreadPriority::kNormal:
      return "kNormal";
    case ThreadPriority::kHigh:
      return "kHigh";
    case ThreadPriority::kVideo:
      return "kVideo";
    case ThreadPriority::kAudio:
      return "kAudio";
    case ThreadPriority::kRealtime:
      return "kRealtime";
  }
  return "Unknown";
}

int main() {
  int policy = SCHED_FIFO;
  int min_prio = sched_get_priority_min(policy);
  int max_prio = sched_get_priority_max(policy);

  std::cout << "SCHED_FIFO min_prio: " << min_prio << std::endl;
  std::cout << "SCHED_FIFO max_prio: " << max_prio << std::endl;

  if (min_prio == -1 || max_prio == -1) {
    std::cerr << "Failed to get priority range for SCHED_FIFO" << std::endl;
    // Try SCHED_OTHER for comparison, though code uses SCHED_FIFO
    policy = SCHED_OTHER;
    min_prio = sched_get_priority_min(policy);
    max_prio = sched_get_priority_max(policy);
    std::cout << "SCHED_OTHER min_prio: " << min_prio << std::endl;
    std::cout << "SCHED_OTHER max_prio: " << max_prio << std::endl;
  }

  if (min_prio != -1 && max_prio != -1) {
    const int top_prio = max_prio - 1;
    const int low_prio = min_prio + 1;

    std::vector<ThreadPriority> priorities = {
        ThreadPriority::kLow,   ThreadPriority::kNormal,
        ThreadPriority::kHigh,  ThreadPriority::kVideo,
        ThreadPriority::kAudio, ThreadPriority::kRealtime};

    for (auto priority : priorities) {
      int sched_priority = 0;
      switch (priority) {
        case ThreadPriority::kLow:
          sched_priority = low_prio;
          break;
        case ThreadPriority::kNormal:
          sched_priority = (low_prio + top_prio - 1) / 2;
          break;
        case ThreadPriority::kHigh:
        case ThreadPriority::kVideo:
          sched_priority = std::max(top_prio - 2, low_prio);
          break;
        case ThreadPriority::kAudio:
          sched_priority = std::max(top_prio - 1, low_prio);
          break;
        case ThreadPriority::kRealtime:
          sched_priority = top_prio;
          break;
      }

      // Set the priority
      sched_param param;
      param.sched_priority = sched_priority;
      if (pthread_setschedparam(pthread_self(), policy, &param) != 0) {
        std::cerr << "Failed to set priority for " << PriorityToString(priority)
                  << std::endl;
        continue;
      }

      // Query Mach basic info
      thread_basic_info_data_t info;
      mach_msg_type_number_t count = THREAD_BASIC_INFO_COUNT;
      kern_return_t kr = thread_info(mach_thread_self(), THREAD_BASIC_INFO,
                                     (thread_info_t)&info, &count);

      if (kr == KERN_SUCCESS) {
        std::string policy_str = "Unknown";
        if (info.policy == 1)
          policy_str = "POLICY_TIMESHARE (1)";
        else if (info.policy == 2)
          policy_str = "POLICY_RR (2)";
        else if (info.policy == 4)
          policy_str = "POLICY_FIFO (4)";
        else
          policy_str = std::to_string(info.policy);

        std::cout << "\n---------------------------------------------------"
                  << std::endl;
        std::cout << "WebRTC Priority: " << PriorityToString(priority)
                  << std::endl;
        std::cout << "  POSIX Priority: " << sched_priority << " (SCHED_FIFO)"
                  << std::endl;
        std::cout << "  Mach Policy:    " << policy_str << std::endl;
        std::cout << "  Mach basic info:" << std::endl;
        std::cout << "    Run State:     " << info.run_state << std::endl;
        std::cout << "    Flags:         " << info.flags << std::endl;
      } else {
        std::cerr << "Failed to get Mach basic info for "
                  << PriorityToString(priority) << std::endl;
      }

      // Try Extended Info
      thread_extended_info_data_t extended_info;
      count = THREAD_EXTENDED_INFO_COUNT;
      kr = thread_info(mach_thread_self(), THREAD_EXTENDED_INFO,
                       (thread_info_t)&extended_info, &count);
      if (kr == KERN_SUCCESS) {
        std::cout << "  Mach extended info:" << std::endl;
        std::cout << "    pth_priority:      " << extended_info.pth_priority
                  << std::endl;
        std::cout << "    pth_max_priority:  " << extended_info.pth_maxpriority
                  << std::endl;
        std::cout << "    pth_policy:        " << extended_info.pth_policy
                  << std::endl;
        std::cout << "    pth_cpu_usage:     " << extended_info.pth_cpu_usage
                  << std::endl;

        if (extended_info.pth_priority != sched_priority) {
          std::cout << "    [!] Mismatch between POSIX and Mach priority!"
                    << std::endl;
        }
      } else {
        std::cout << "  Failed to get Extended Info" << std::endl;
      }
    }
    std::cout << "---------------------------------------------------"
              << std::endl;
  }

  return 0;
}
