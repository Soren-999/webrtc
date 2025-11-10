/*
 *  Copyright 2011 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <fcntl.h>   // IWYU pragma: keep
#include <unistd.h>  // IWYU pragma: keep

#include <chrono>
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "absl/flags/usage.h"
#include "absl/functional/any_invocable.h"
#include "examples/peerconnection/server/data_socket.h"
#include "examples/peerconnection/server/peer_channel.h"
#include "rtc_base/checks.h"
#include "rtc_base/synchronization/mutex.h"
#include "rtc_base/thread_annotations.h"

#if defined(WEBRTC_POSIX)
#include <sys/select.h>
#endif

// As of now, no components in peerconnection_server rely on WebRTC components
// that change its behavior based on a field trial, so this flag is currently
// unused. See peerconnection_client for example how this command line flag
// can be used and propagated.
ABSL_FLAG(
    std::string,
    force_fieldtrials,
    "",
    "Field trials control experimental features. This flag specifies the field "
    "trials in effect. E.g. running with "
    "--force_fieldtrials=WebRTC-FooFeature/Enabled/ "
    "will assign the group Enabled to field trial WebRTC-FooFeature. Multiple "
    "trials are separated by \"/\"");
ABSL_FLAG(int, port, 8888, "default: 8888");

namespace {
static const size_t kMaxConnections = (FD_SETSIZE - 2);
const auto g_main_thread_id = std::this_thread::get_id();

bool IsMainThread() {
  return std::this_thread::get_id() == g_main_thread_id;
}

std::string thread_prefix() {
  return IsMainThread() ? "[main] " : "[worker] ";
}

}  // namespace

void HandleBrowserRequest(DataSocket* ds, bool* quit) {
  RTC_DCHECK(ds && ds->valid());
  RTC_DCHECK(quit);

  const std::string& path = ds->request_path();

  *quit = (path.compare("/quit") == 0);

  if (*quit) {
    ds->Send("200 OK", true, "text/html", "",
             "<html><body>Quitting...</body></html>");
  } else if (ds->method() == DataSocket::OPTIONS) {
    // We'll get this when a browsers do cross-resource-sharing requests.
    // The headers to allow cross-origin script support will be set inside
    // Send.
    ds->Send("200 OK", true, "", "", "");
  } else {
    // Here we could write some useful output back to the browser depending on
    // the path.
    printf("Received an invalid request: %s\n", ds->request_path().c_str());
    ds->Send("500 Sorry", true, "text/html", "",
             "<html><body>Sorry, not yet implemented</body></html>");
  }
}

// A simulated external async operation (e.g., I/O) that performs an
// action on a worker thread.
struct AsyncWorkerThreadTask {
  bool await_ready() const noexcept {
    std::cout << thread_prefix()
              << "AsyncWorkerThreadTask::await_ready (returning false)\n";
    return false;
  }
  void await_suspend(std::coroutine_handle<> h) const {
    std::cout << thread_prefix() << "AsyncWorkerThreadTask::await_suspend\n";
    // TODO(tommi): This could just do a PostTask();
    std::thread([h = std::move(h)] {
      std::cout << thread_prefix()
                << "AsyncWorkerThreadTask - Async operation starting on thread "
                << std::this_thread::get_id() << "\n";
      // Resume the co-routine. This will cause the coroutine to perform work in
      // the current context (worker thread).
      h.resume();
    }).detach();
  }
  void await_resume() const noexcept {
    std::cout << thread_prefix() << "AsyncWorkerThreadTask::await_resume\n";
  }
};

struct Task {
  struct promise_type {
    Task get_return_object() {
      std::cout << thread_prefix() << "Task::get_return_object()\n";
      return {};
    }
    std::suspend_never initial_suspend() {
      std::cout << thread_prefix() << "Task::initial_suspend()\n";
      return {};
    }
    std::suspend_never final_suspend() noexcept {
      std::cout << thread_prefix() << "Task::final_suspend()\n";
      return {};
    }
    void return_void() {
      std::cout << thread_prefix() << "Task::return_void()\n";
    }
    void unhandled_exception() { RTC_CHECK_NOTREACHED(); }
  };
};

// The Scheduler that runs on a specific thread.
struct MainScheduler {
  explicit MainScheduler(absl::AnyInvocable<void()> wakeup)
      : wake_up_(std::move(wakeup)) {}

  // Push a handle onto this thread's queue
  void schedule(std::coroutine_handle<> h) {
    std::cout << thread_prefix() << "MainScheduler::schedule()\n";
    {
      webrtc::MutexLock lock(&mutex_);
      task_queue_.push_back(h);
    }
    wake_up_();
  }

  // Process all tasks currently in the queue
  void process_pending_tasks() {
    RTC_DCHECK(IsMainThread());
    // TODO(tommi): Here could set TQ as current and process items.
    std::cout << thread_prefix() << "MainScheduler::process_pending_tasks()\n";
    do {
      auto handle = Pop();
      if (!handle)
        break;
      if (!handle.done()) {
        std::cout
            << thread_prefix()
            << "MainScheduler::process_pending_tasks() - calling resume()\n";
        handle.resume();
      }
    } while (true);
    std::cout << thread_prefix()
              << "MainScheduler::process_pending_tasks() - done\n";
  }

  // The Awaiter that ties a coroutine to the MainScheduler
  struct ScheduleOnLocalThread {
    MainScheduler& scheduler;

    bool await_ready() const noexcept {
      // Return false to always suspend. `await_suspend` will be called.
      // TODO(tommi): await_ready() could return true if called on the
      // target TQ.
      std::cout << thread_prefix()
                << "MainScheduler::await_ready() - returning false\n";
      return false;
    }

    void await_suspend(std::coroutine_handle<> h) const noexcept {
      std::cout << thread_prefix() << "MainScheduler::await_suspend()\n";
      scheduler.schedule(h);
    }

    void await_resume() const noexcept {}
  };

  // Helper to get the awaitable
  ScheduleOnLocalThread schedule_here() { return ScheduleOnLocalThread{*this}; }

 private:
  std::coroutine_handle<> Pop() {
    webrtc::MutexLock lock(&mutex_);
    if (task_queue_.empty())
      return nullptr;
    std::coroutine_handle<> handle = task_queue_.front();
    task_queue_.pop_front();
    return handle;
  }

  webrtc::Mutex mutex_;
  std::deque<std::coroutine_handle<>> task_queue_ RTC_GUARDED_BY(&mutex_);
  absl::AnyInvocable<void()> wake_up_;
};

// Called from the main thread, starts a task on a worker thread, does some work
// on the worker thread then returns back to the main thread.
Task HoppingCoroutine(MainScheduler& main_thread_scheduler) {
  std::cout << thread_prefix() << "Coroutine started on thread "
            << std::this_thread::get_id() << "\n";
  RTC_DCHECK(IsMainThread());

  // 1. Switch to a worker thread
  std::cout << thread_prefix()
            << "HoppingCoroutine() calling co_await AsyncWorkerThreadTask{}\n";
  co_await AsyncWorkerThreadTask{};
  // We are now on the worker thread.
  RTC_DCHECK(!IsMainThread());
  std::cout << thread_prefix() << "HoppingCoroutine() resumed on thread "
            << std::this_thread::get_id() << " (should not be main).\n";
  // Simulate some work happening.
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  // 2. Switch back to the main thread by using `main_thread_scheduler`.
  std::cout << thread_prefix()
            << "HoppingCoroutine() switching back to main thread...\n";
  co_await main_thread_scheduler.schedule_here();
  RTC_DCHECK(IsMainThread());
  std::cout << thread_prefix()
            << "HoppingCoroutine() final continuation on thread "
            << std::this_thread::get_id() << "\n";
}

void set_nonblocking(int fd) {
  int flags = fcntl(fd, F_GETFL, 0);
  if (flags != -1)
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

void WakeUpSelect(int pipe_write_fd) {
  char wake_msg = '!';
  write(pipe_write_fd, &wake_msg, sizeof(wake_msg));
}

int main(int argc, char* argv[]) {
  // co_main(argc, argv);

  absl::SetProgramUsageMessage(
      "Example usage: ./peerconnection_server --port=8888\n");
  absl::ParseCommandLine(argc, argv);

  int port = absl::GetFlag(FLAGS_port);

  // Abort if the user specifies a port that is outside the allowed
  // range [1, 65535].
  if ((port < 1) || (port > 65535)) {
    printf("Error: %i is not a valid port.\n", port);
    return -1;
  }

  // TODO(tommi): Use QueueUserAPC on Windows to interrupt select().
  int self_pipe[2];
  if (pipe(self_pipe) == -1) {
    fprintf(stderr, "Error: Couldn't set up self pipe\n");
    return 1;
  }

  set_nonblocking(self_pipe[0]);  // Read end
  set_nonblocking(self_pipe[1]);  // Write end

  MainScheduler main_thread_scheduler([fd = self_pipe[1]]() {
    printf("Async WakeUpSelect\n");
    WakeUpSelect(fd);
  });

  ListeningSocket listener;
  if (!listener.Create()) {
    printf("Failed to create server socket\n");
    return -1;
  } else if (!listener.Listen(port)) {
    printf("Failed to listen on server socket\n");
    return -1;
  }

  // Test a single async co-routine that runs on a separate thread but finishes
  // on the main thread.
  HoppingCoroutine(main_thread_scheduler);

  printf("Server listening on port %i\n", port);

  PeerChannel clients;
  typedef std::vector<DataSocket*> SocketArray;
  SocketArray sockets;
  bool quit = false;

  while (!quit) {
    fd_set socket_set;
    FD_ZERO(&socket_set);
    // Internal self-pipe comms.
    FD_SET(self_pipe[0], &socket_set);

    if (listener.valid()) {
      FD_SET(listener.socket(), &socket_set);
    }

    for (SocketArray::iterator i = sockets.begin(); i != sockets.end(); ++i)
      FD_SET((*i)->socket(), &socket_set);

    struct timeval timeout = {.tv_sec = 10, .tv_usec = 0};
    if (select(FD_SETSIZE, &socket_set, nullptr, nullptr, &timeout) ==
        SOCKET_ERROR) {
      printf("select failed\n");
      break;
    }

    if (FD_ISSET(self_pipe[0], &socket_set)) {
      // Drain the self pipe.
      char buf[16];
      int bytes_read = read(self_pipe[0], buf, sizeof(buf));
      RTC_DCHECK_GE(bytes_read, sizeof(char));
      printf("execute pending co-routines\n");
      main_thread_scheduler.process_pending_tasks();
    }

    for (SocketArray::iterator i = sockets.begin(); i != sockets.end(); ++i) {
      DataSocket* s = *i;
      bool socket_done = true;
      if (FD_ISSET(s->socket(), &socket_set)) {
        if (s->OnDataAvailable(&socket_done) && s->request_received()) {
          ChannelMember* member = clients.Lookup(s);
          if (member || PeerChannel::IsPeerConnection(s)) {
            if (!member) {
              if (s->PathEquals("/sign_in")) {
                clients.AddMember(s);
              } else {
                printf("No member found for: %s\n", s->request_path().c_str());
                s->Send("500 Error", true, "text/plain", "",
                        "Peer most likely gone.");
              }
            } else if (member->is_wait_request(s)) {
              // no need to do anything.
              socket_done = false;
            } else {
              ChannelMember* target = clients.IsTargetedRequest(s);
              if (target) {
                member->ForwardRequestToPeer(s, target);
              } else if (s->PathEquals("/sign_out")) {
                s->Send("200 OK", true, "text/plain", "", "");
              } else {
                printf("Couldn't find target for request: %s\n",
                       s->request_path().c_str());
                s->Send("500 Error", true, "text/plain", "",
                        "Peer most likely gone.");
              }
            }
          } else {
            HandleBrowserRequest(s, &quit);
            if (quit) {
              printf("Quitting...\n");
              FD_CLR(listener.socket(), &socket_set);
              listener.Close();
              clients.CloseAll();
            }
          }
        }
      } else {
        socket_done = false;
      }

      if (socket_done) {
        printf("Disconnecting socket\n");
        clients.OnClosing(s);
        RTC_DCHECK(s->valid());  // Close must not have been called yet.
        FD_CLR(s->socket(), &socket_set);
        delete (*i);
        i = sockets.erase(i);
        if (i == sockets.end())
          break;
      }
    }

    clients.CheckForTimeout();

    if (FD_ISSET(listener.socket(), &socket_set)) {
      DataSocket* s = listener.Accept();
      if (sockets.size() >= kMaxConnections) {
        delete s;  // sorry, that's all we can take.
        printf("Connection limit reached\n");
      } else {
        sockets.push_back(s);
        printf("New connection...\n");
      }
    }
  }

  close(self_pipe[0]);
  close(self_pipe[1]);

  for (SocketArray::iterator i = sockets.begin(); i != sockets.end(); ++i)
    delete (*i);
  sockets.clear();

  return 0;
}
