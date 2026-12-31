// IV6: how many finished frames the game may be ahead of the 64-bit program. The number comes from presentSemaphoreMaxFrames;
// IV6_FramesAhead(n) changes it while the game runs (test runs compare values on one spot with it). Each call also writes down what the
// time since the last call was like: how often the game waited, and how old a frame was when the 64-bit program had finished it.
#pragma once
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

namespace bridge_util {
  class FramesAhead {
  public:
    static constexpr int kMost = 8;
    // Room in the semaphore, more than ever needed: a frame is handed over BEFORE its permit is taken, so a quick 64-bit program gives the permit
    // back while the count is still full. With a maximum equal to the setting Windows refused that and the permit was gone for good: 2 frames
    // ahead were 1 in truth, and 1 was lock-step.
    static constexpr long kRoom = 32;
    static FramesAhead& get() { static FramesAhead f; return f; }

    // Any thread. n < 0: only ask. 0 = lock-step, the game waits until the 64-bit program has finished this very frame.
    int ask(const int n) {
      if (n >= 0) {
        m_want = std::min(n, kMost);
        m_calls++;
      }
      return m_want.load();
    }
    void start(const int n) { m_want = n; m_have = n; }

    // Drawing thread, right after a frame was handed over. give(k) lets k more frames through; returns true when one more has to be waited for.
    template<class Give> bool before(Give give, std::string& report) {
      m_t0 = now();
      m_sent[++m_n % 64] = m_t0;
      const uint32_t calls = m_calls.load();
      if (calls != m_seen) {
        m_seen = calls;
        char s[240];
        if (m_frames) {
          sprintf_s(s, "[ahead] %d: %u frames, %.2f ms each; the game waited in %.0f%% of them, %.2f ms on average; a finished frame was %.2f ms old (measured on %u)",
                    m_have, m_frames, (m_t0 - m_since) / m_frames, 100. * m_waits / m_frames, m_waits ? m_waited / m_waits : 0., m_olds ? m_old / m_olds : 0., m_olds);
          report = s;
        }
        m_frames = m_waits = m_olds = 0;
        m_waited = m_old = 0;
        m_since = m_t0;
      }
      const int want = m_want.load();
      bool more = false;
      if (want > m_have) {
        give(want - m_have);
        m_have = want;
        m_calm = 0;
      } else if (want < m_have) {
        more = true;
        m_have--;
        m_calm = 0;
      }
      return more;
    }
    void after() {
      const double t1 = now(), took = t1 - m_t0;
      m_frames++;
      m_calm++;
      if (took > .05) {
        m_waits++;
        m_waited += took;
        // It had to wait, so the frame m_have back was finished just now.
        if (m_calm > uint32_t(m_have) + 2) {
          m_old += t1 - m_sent[(m_n - m_have) % 64];
          m_olds++;
        }
      }
    }

  private:
    static double now() {
      static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1000. / double(q.QuadPart); }();
      LARGE_INTEGER t;
      QueryPerformanceCounter(&t);
      return double(t.QuadPart) * f;
    }
    std::atomic<int> m_want { 1 };
    std::atomic<uint32_t> m_calls { 0 };
    int m_have = 1;
    uint32_t m_seen = 0, m_frames = 0, m_waits = 0, m_olds = 0, m_calm = 0;
    uint64_t m_n = 0;
    double m_t0 = 0, m_since = 0, m_waited = 0, m_old = 0, m_sent[64] = {};
  };
}
