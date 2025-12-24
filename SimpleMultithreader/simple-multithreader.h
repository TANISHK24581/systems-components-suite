#ifndef SIMPLE_MULTITHREADER_H
#define SIMPLE_MULTITHREADER_H


#include <pthread.h>
#include <time.h>
#include <unistd.h>

#include <iostream>
#include <vector>
#include <functional>
#include <algorithm>
#include <stdexcept>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <memory>    
#include <climits>   

int user_main(int argc, char **argv);

namespace simple_multithreader_internal {

struct For1DArgs {
  int start_t; 
  int end_t;   
  int low;
  int high;
  std::function<void(int)> func;
};

struct For2DArgs {
  int start_t; 
  int end_t;   
  int low1;
  int high1;
  int low2;
  int high2;
  std::function<void(int,int)> func;
};

static void* for1d_thread_func(void* arg_void) {
  std::unique_ptr<For1DArgs> args(static_cast<For1DArgs*>(arg_void));
  if (!args || !args->func) return nullptr;
  for (int t = args->start_t; t < args->end_t; ++t) {
    int i = args->low + t;                
    if (i < args->low || i >= args->high) continue;
    args->func(i);
  }
  return nullptr;
}

static void* for2d_thread_func(void* arg_void) {
  std::unique_ptr<For2DArgs> args(static_cast<For2DArgs*>(arg_void));
  if (!args || !args->func) return nullptr;
  int inner_len = args->high2 - args->low2;
  if (inner_len <= 0) return nullptr; // safety
  for (int t = args->start_t; t < args->end_t; ++t) {
    int i = args->low1 + (t / inner_len);
    int j = args->low2 + (t % inner_len);
    if (i < args->low1 || i >= args->high1) continue;
    if (j < args->low2 || j >= args->high2) continue;
    args->func(i, j);
  }
  return nullptr;
}

static std::vector<std::pair<int,int>> partition_ranges(int total, int numParts) {
  std::vector<std::pair<int,int>> ranges;
  ranges.reserve(std::max(0, numParts));
  if (numParts <= 0) return ranges;
  int base = total / numParts;
  int rem = total % numParts;
  int cur = 0;
  for (int p = 0; p < numParts; ++p) {
    int add = base + (p < rem ? 1 : 0);
    int start = cur;
    int end = cur + add;
    ranges.emplace_back(start, end);
    cur = end;
  }
  return ranges;
}

static double monotonic_now() {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
    return 0.0;
  }
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

} // namespace simple_multithreader_internal

inline void parallel_for(int low, int high, std::function<void(int)> &&lambda, int numThreads) {
  using namespace simple_multithreader_internal;

  if (numThreads <= 0) {
    std::cerr << "parallel_for error: numThreads must be >= 1\n";
    throw std::invalid_argument("numThreads must be >= 1");
  }
  if (low >= high) {
    double t0 = monotonic_now();
    double t1 = monotonic_now();
    std::cout << "[parallel_for 1D] empty range (" << low << "," << high << ") time: " << (t1 - t0) << " s\n";
    return;
  }

  int total_iters = high - low;
  double t_start = monotonic_now();

  // Partition flattened iteration space among numThreads
  std::vector<std::pair<int,int>> parts = partition_ranges(total_iters, numThreads);
  int nCreate = std::max(0, numThreads - 1);
  std::vector<pthread_t> tids(nCreate);
  std::vector<simple_multithreader_internal::For1DArgs*> arg_ptrs;
  arg_ptrs.reserve(numThreads);


  for (int p = 0; p < numThreads; ++p) {
    auto* a = new simple_multithreader_internal::For1DArgs();
    a->start_t = parts[p].first;
    a->end_t   = parts[p].second;
    a->low = low;
    a->high = high;
    a->func = lambda; // std::function copy
    arg_ptrs.push_back(a);
  }

  int p;
  for (p = 0; p < nCreate; ++p) {
    int rc = pthread_create(&tids[p], nullptr, &for1d_thread_func, static_cast<void*>(arg_ptrs[p]));
    if (rc != 0) {
      // cleanup: for pointers not transferred (non-null) delete them
      for (size_t k = 0; k < arg_ptrs.size(); ++k) {
        if (arg_ptrs[k]) { delete arg_ptrs[k]; arg_ptrs[k] = nullptr; }
      }
      std::cerr << "parallel_for error: pthread_create failed: " << std::strerror(rc) << "\n";
      throw std::runtime_error("pthread_create failed");
    }
    arg_ptrs[p] = nullptr;
  }

  int main_part = numThreads - 1;
  if (main_part >= 0) {
    auto* main_args = arg_ptrs[main_part];
    if (main_args) {
      for (int t = main_args->start_t; t < main_args->end_t; ++t) {
        int i = main_args->low + t;
        if (i < main_args->low || i >= main_args->high) continue;
        main_args->func(i);
      }
      delete main_args;
      arg_ptrs[main_part] = nullptr;
    }
  }

  for (int j = 0; j < nCreate; ++j) {
    void* res = nullptr;
    int rc = pthread_join(tids[j], &res);
    if (rc != 0) {
      std::cerr << "parallel_for error: pthread_join failed: " << std::strerror(rc) << "\n";
    
    }
  }

  double t_end = monotonic_now();
  std::cout << "[parallel_for 1D] range [" << low << "," << high << ")"
            << " threads=" << numThreads
            << " time=" << (t_end - t_start) << " s\n";
}

inline void parallel_for(int low1, int high1, int low2, int high2, std::function<void(int,int)> &&lambda, int numThreads) {
  using namespace simple_multithreader_internal;

  if (numThreads <= 0) {
    std::cerr << "parallel_for error: numThreads must be >= 1\n";
    throw std::invalid_argument("numThreads must be >= 1");
  }
  if (low1 >= high1 || low2 >= high2) {
    double t0 = monotonic_now();
    double t1 = monotonic_now();
    std::cout << "[parallel_for 2D] empty range -> time: " << (t1 - t0) << " s\n";
    return;
  }

  long outer = static_cast<long>(high1) - static_cast<long>(low1);
  long inner = static_cast<long>(high2) - static_cast<long>(low2);
  long long total_iters_ll = outer * inner;
  if (total_iters_ll <= 0) {
    double t0 = monotonic_now();
    double t1 = monotonic_now();
    std::cout << "[parallel_for 2D] empty range -> time: " << (t1 - t0) << " s\n";
    return;
  }
  if (total_iters_ll > INT32_MAX) {
    std::cerr << "parallel_for error: too many iterations (exceeds " << INT32_MAX << ")\n";
    throw std::overflow_error("too many iterations for 2D parallel_for");
  }

  int total_iters = static_cast<int>(total_iters_ll);
  double t_start = monotonic_now();

  std::vector<std::pair<int,int>> parts = partition_ranges(total_iters, numThreads);
  int nCreate = std::max(0, numThreads - 1);
  std::vector<pthread_t> tids(nCreate);
  std::vector<simple_multithreader_internal::For2DArgs*> arg_ptrs;
  arg_ptrs.reserve(numThreads);

  for (int p = 0; p < numThreads; ++p) {
    auto* a = new simple_multithreader_internal::For2DArgs();
    a->start_t = parts[p].first;
    a->end_t   = parts[p].second;
    a->low1 = low1;
    a->high1 = high1;
    a->low2 = low2;
    a->high2 = high2;
    a->func = lambda;
    arg_ptrs.push_back(a);
  }

  int p;
  for (p = 0; p < nCreate; ++p) {
    int rc = pthread_create(&tids[p], nullptr, &for2d_thread_func, static_cast<void*>(arg_ptrs[p]));
    if (rc != 0) {
      for (size_t k = 0; k < arg_ptrs.size(); ++k) {
        if (arg_ptrs[k]) { delete arg_ptrs[k]; arg_ptrs[k] = nullptr; }
      }
      std::cerr << "parallel_for error: pthread_create failed: " << std::strerror(rc) << "\n";
      throw std::runtime_error("pthread_create failed");
    }
    arg_ptrs[p] = nullptr;
  }

  // main thread executes the last partition
  int main_part = numThreads - 1;
  if (main_part >= 0) {
    auto* main_args = arg_ptrs[main_part];
    if (main_args) {
      int inner_len = main_args->high2 - main_args->low2;
      if (inner_len > 0) {
        for (int t = main_args->start_t; t < main_args->end_t; ++t) {
          int i = main_args->low1 + (t / inner_len);
          int j = main_args->low2 + (t % inner_len);
          if (i < main_args->low1 || i >= main_args->high1) continue;
          if (j < main_args->low2 || j >= main_args->high2) continue;
          main_args->func(i, j);
        }
      }
      delete main_args;
      arg_ptrs[main_part] = nullptr;
    }
  }

  for (int j = 0; j < nCreate; ++j) {
    void* res = nullptr;
    int rc = pthread_join(tids[j], &res);
    if (rc != 0) {
      std::cerr << "parallel_for error: pthread_join failed: " << std::strerror(rc) << "\n";
    }
  }

  double t_end = monotonic_now();
  std::cout << "[parallel_for 2D] range [" << low1 << "," << high1 << ") x [" << low2 << "," << high2 << ")"
            << " threads=" << numThreads
            << " time=" << (t_end - t_start) << " s\n";
}

inline void demonstration(std::function<void()> && lambda) {
  lambda();
}

int main(int argc, char **argv) {
  int x = 5, y = 1;
  auto lambda1 = [ x, &y ](void) {
    y = 5;
    std::cout << "====== Welcome to Assignment-" << y << " of the CSE231(A) ======\n";
  };
  demonstration(std::move(lambda1));

  int rc = user_main(argc, argv);

  auto lambda2 = []() {
    std::cout << "====== Hope you enjoyed CSE231(A) ======\n";
  };
  demonstration(std::move(lambda2));
  return rc;
}


#define main user_main

#endif 
