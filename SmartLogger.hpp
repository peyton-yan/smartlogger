#pragma once

#include <chrono>
#include <ctime>
#include <functional>
#include <iomanip>
#include <iostream>
#include <list>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace smart {

template <typename T, typename U>
struct DecayEquiv : std::is_same<typename std::decay<T>::type, U>::type {};

template <typename... Args>
struct DecayEquiv<std::tuple<Args...>, void> : std::false_type {};

template <template <typename...> class Template, typename T>
struct is_instantiation_of : std::false_type {};

template <template <typename...> class Template, typename... Args>
struct is_instantiation_of<Template, Template<Args...>> : std::true_type {};

template <template <typename...> class Template, typename T>
inline constexpr bool is_instantiation_of_v =
    is_instantiation_of<Template, T>::value;

template <typename... Args>
struct is_instantiation_of<std::vector, std::vector<Args...>> : std::true_type {
};

template <typename... Args>
struct is_instantiation_of<std::list, std::list<Args...>> : std::true_type {};

template <typename... Args>
struct is_instantiation_of<std::map, std::map<Args...>> : std::true_type {};

class SmartPrinter {
 public:
  explicit SmartPrinter(const std::string &separator) : separator_(separator) {}

  template <typename... Args>
  constexpr auto operator()(Args &&...args) {
    PrintAll(std::forward<Args>(args)...);
    return *this;
  }

 private:
  template <typename... Args>
  void PrintTuple(const std::tuple<Args...> &tup) {
    std::cout << "(";
    std::apply(
        [this](auto &&...args) {
          size_t index = 0;
          auto print_element = [&](auto &&arg) {
            Print(arg, std::false_type{});
            if (++index < sizeof...(Args)) {
              std::cout << ", ";
            }
          };
          (print_element(std::forward<decltype(args)>(args)), ...);
        },
        tup);
    std::cout << ")";
  }

  template <typename T>
  void Print(const T &value, std::true_type /* is_bool */) {
    std::cout << (value ? "true" : "false");
  }

  template <typename T>
  void Print(const T &value, std::false_type /* is_bool */) {
    if constexpr (is_instantiation_of_v<std::tuple, T>) {
      PrintTuple(value);
    } else if constexpr (is_instantiation_of_v<std::vector, T> ||
                         is_instantiation_of_v<std::list, T>) {
      std::cout << "[";
      for (auto it = value.begin(); it != value.end();) {
        Print(*it, std::false_type{});
        if (++it != value.end()) {
          std::cout << ", ";
        }
      }
      std::cout << "]";
    }
    // 处理关联容器(map)
    else if constexpr (is_instantiation_of_v<std::map, T>) {
      std::cout << "{";
      for (auto it = value.begin(); it != value.end();) {
        Print(it->first, std::false_type{});
        std::cout << ": ";
        Print(it->second, std::false_type{});
        if (++it != value.end()) {
          std::cout << ", ";
        }
      }
      std::cout << "}";
    } else if constexpr (std::is_pointer_v<T>) {
      if constexpr (std::is_same_v<T, const char *>) {
        std::cout << value;
      } else {
        std::cout << value;
      }
    } else if constexpr (std::is_array_v<T> &&
                         std::is_same_v<std::remove_extent_t<T>, char>) {
      std::cout << value;
    } else if constexpr (std::is_arithmetic_v<T>) {
      std::cout << value;
    } else if constexpr (std::is_same_v<T, std::initializer_list<
                                               typename T::value_type>>) {
      std::cout << "{";
      for (auto it = value.begin(); it != value.end();) {
        std::cout << *it;
        if (++it != value.end()) {
          std::cout << ", ";
        }
      }
      std::cout << "}";
    } else {
      std::cout << value;
    }
  }

  template <typename... Args>
  void PrintAll(Args &&...args) {
    bool first = true;
    auto print_with_sep = [&](auto &&arg) {
      if (!first) {
        std::cout << separator_;
      }
      Print(std::forward<decltype(arg)>(arg),
            std::integral_constant<bool,
                                   DecayEquiv<decltype(arg), bool>::value>{});
      first = false;
    };
    (print_with_sep(std::forward<Args>(args)), ...);
  }

  std::string separator_;
};

class SmartLogger {
 public:
  static SmartLogger &Instance(const std::string &separator = " ") {
    static SmartLogger instance(separator);
    return instance;
  }

  void End(bool end_line = true) {
    std::lock_guard<std::mutex> lock(mutex_);
    printer_(console_end_);
    if (end_line) {
      std::cout << std::endl;
    }
  }

  template <typename... Args>
  SmartLogger &operator()(Args &&...args) {
    std::lock_guard<std::mutex> lock(mutex_);
    printer_(std::forward<Args>(args)...);
    return *this;
  }

  template <typename... Args>
  SmartLogger &CFormat(const char *format, Args &&...args) {
    std::lock_guard<std::mutex> lock(mutex_);
    constexpr int kInitialBufferSize = 256;
    std::vector<char> buffer(kInitialBufferSize);

    int required_size =
        std::snprintf(buffer.data(), buffer.size(), format, args...);
    if (required_size >= static_cast<int>(buffer.size())) {
      buffer.resize(required_size + 1);
      std::snprintf(buffer.data(), buffer.size(), format, args...);
    }
    printer_(buffer.data());
    return *this;
  }

  template <typename T>
  SmartLogger &operator<<(const T &data) {
    std::lock_guard<std::mutex> lock(mutex_);
    printer_(data);
    return *this;
  }

  template <typename... Args>
  SmartLogger &Info(Args &&...args) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << console_end_;
    PrintDateTime();
    PrintLabel("[INFO]");
    printer_(std::forward<Args>(args)...);
    return *this;
  }

  template <typename... Args>
  SmartLogger &Warn(Args &&...args) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << console_yellow_;
    PrintDateTime();
    PrintLabel("[WARN]");
    printer_(std::forward<Args>(args)...);
    std::cout << console_end_;
    return *this;
  }

  template <typename... Args>
  SmartLogger &Error(Args &&...args) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << console_red_;
    PrintDateTime();
    PrintLabel("[ERR]");
    printer_(std::forward<Args>(args)...);
    std::cout << console_end_;
    return *this;
  }

  SmartLogger(const SmartLogger &) = delete;
  SmartLogger &operator=(const SmartLogger &) = delete;

 private:
  explicit SmartLogger(const std::string &separator) : printer_(separator) {}

  void PrintLabel(const std::string &label) {
    std::cout << std::setw(7) << std::right << label << " ";
  }

  void PrintDateTime() {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buffer;

#if defined(_WIN32)
    localtime_s(&tm_buffer, &in_time_t);
#else
    localtime_r(&in_time_t, &tm_buffer);
#endif

    std::stringstream ss;
    ss << std::put_time(&tm_buffer, "%Y-%m-%d %T");
    printer_(ss.str());
  }

  SmartPrinter printer_;
  std::mutex mutex_;
  const std::string console_red_ = "\033[1;31m";
  const std::string console_yellow_ = "\033[1;33m";
  const std::string console_end_ = "\033[0m";
};

}  // namespace smart

extern smart::SmartLogger &Logger;
