#ifndef PP_COMMON_RESULT_OR_ERROR_H
#define PP_COMMON_RESULT_OR_ERROR_H

#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

// GCC 14 at -O2 and up warns, falsely, that an error's members "may be used uninitialized" where a result passed by
// value is destroyed inside std::function's call; it warns the same of std::variant there, and GCC 12 and clang do not.
// A result runs ~E only on an error it built, so the warning is silenced where the error is destroyed.
#if defined(__GNUC__) && !defined(__clang__)
#define PP_ROE_DESTROY_BEGIN _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
#define PP_ROE_DESTROY_END _Pragma("GCC diagnostic pop")
#else
#define PP_ROE_DESTROY_BEGIN
#define PP_ROE_DESTROY_END
#endif

namespace pp {

struct RoeErrorBase {
  int32_t code;
  int32_t category;
  std::string message;
  std::string user;

  RoeErrorBase() : code(-1), category(0), message(""), user("") {}

  RoeErrorBase(int32_t c, const std::string& msg) : code(c), category(0), message(msg), user("") {}

  RoeErrorBase(int32_t c, std::string&& msg) : code(c), category(0), message(std::move(msg)), user("") {}

  explicit RoeErrorBase(const std::string& msg) : code(-1), category(0), message(msg), user("") {}

  explicit RoeErrorBase(std::string&& msg) : code(-1), category(0), message(std::move(msg)), user("") {}
};

template <typename T, typename E = std::string>
class ResultOrError {
public:
  ResultOrError(const T& value) : hasValue_(true) {
    using StorageType = typename std::remove_reference<T>::type;
    new (&storage_) StorageType(value);
  }

  template <typename U = T, typename = typename std::enable_if<!std::is_reference<U>::value>::type>
  ResultOrError(T&& value) : hasValue_(true) {
    new (&storage_) T(std::move(value));
  }

  template <typename U = E, typename = typename std::enable_if<std::is_base_of<RoeErrorBase, U>::value>::type>
  ResultOrError(const E& err) : hasValue_(false) {
    new (&storage_) E(err);
  }

  template <typename U = E, typename = typename std::enable_if<std::is_base_of<RoeErrorBase, U>::value>::type>
  ResultOrError(E&& err) : hasValue_(false) {
    new (&storage_) E(std::move(err));
  }

  static ResultOrError error(const E& err) { return ResultOrError(ErrorTag{}, err); }

  static ResultOrError error(E&& err) { return ResultOrError(ErrorTag{}, std::move(err)); }

  ResultOrError(const ResultOrError& other) : hasValue_(other.hasValue_) {
    if (hasValue_) {
      using StorageType = typename std::remove_reference<T>::type;
      new (&storage_) StorageType(*reinterpret_cast<const StorageType*>(&other.storage_));
    } else {
      new (&storage_) E(*reinterpret_cast<const E*>(&other.storage_));
    }
  }

  ResultOrError(ResultOrError&& other) noexcept : hasValue_(other.hasValue_) {
    if (hasValue_) {
      using StorageType = typename std::remove_reference<T>::type;
      new (&storage_) StorageType(std::move(*reinterpret_cast<StorageType*>(&other.storage_)));
    } else {
      new (&storage_) E(std::move(*reinterpret_cast<E*>(&other.storage_)));
    }
  }

  ~ResultOrError() { destroy(); }

  // Copies first, so a copy that throws leaves this result as it was. The copy then goes in by the noexcept move
  // assignment, so a T whose move throws ends the program here, as it does in move assignment.
  ResultOrError& operator=(const ResultOrError& other) {
    if (this != &other) {
      ResultOrError copy(other);
      *this = std::move(copy);
    }
    return *this;
  }

  ResultOrError& operator=(ResultOrError&& other) noexcept {
    if (this != &other) {
      destroy();
      hasValue_ = other.hasValue_;
      if (hasValue_) {
        using StorageType = typename std::remove_reference<T>::type;
        new (&storage_) StorageType(std::move(*reinterpret_cast<StorageType*>(&other.storage_)));
      } else {
        new (&storage_) E(std::move(*reinterpret_cast<E*>(&other.storage_)));
      }
    }
    return *this;
  }

  bool isOk() const { return hasValue_; }
  bool isError() const { return !hasValue_; }
  explicit operator bool() const { return hasValue_; }

  const T& value() const {
    if (!hasValue_) {
      throw std::runtime_error("Attempting to access value of error result");
    }
    using StorageType = typename std::remove_reference<T>::type;
    return *reinterpret_cast<const StorageType*>(&storage_);
  }

  T& value() {
    if (!hasValue_) {
      throw std::runtime_error("Attempting to access value of error result");
    }
    using StorageType = typename std::remove_reference<T>::type;
    return *reinterpret_cast<StorageType*>(&storage_);
  }

  T valueOr(const T& defaultValue) const { return hasValue_ ? value() : defaultValue; }

  const E& error() const {
    if (hasValue_) {
      throw std::runtime_error("Attempting to access error of success result");
    }
    return *reinterpret_cast<const E*>(&storage_);
  }

  E& error() {
    if (hasValue_) {
      throw std::runtime_error("Attempting to access error of success result");
    }
    return *reinterpret_cast<E*>(&storage_);
  }

  const T& operator*() const { return value(); }
  T& operator*() { return value(); }

  // A const result gives a const pointer (it gave a non-const one, which did not compile once used).
  template <typename U = T>
  typename std::enable_if<!std::is_reference<U>::value, const typename std::remove_reference<T>::type*>::type
  operator->() const {
    using StorageType = typename std::remove_reference<T>::type;
    return reinterpret_cast<const StorageType*>(&storage_);
  }

  template <typename U = T>
  typename std::enable_if<!std::is_reference<U>::value, typename std::remove_reference<T>::type*>::type operator->() {
    using StorageType = typename std::remove_reference<T>::type;
    return reinterpret_cast<StorageType*>(&storage_);
  }

private:
  struct ErrorTag {};

  // Builds the error in the constructor, so an error whose copy throws is never destroyed unbuilt.
  template <typename A>
  ResultOrError(ErrorTag, A&& err) : hasValue_(false) {
    new (&storage_) E(std::forward<A>(err));
  }

  PP_ROE_DESTROY_BEGIN
  void destroy() {
    if (hasValue_) {
      using StorageType = typename std::remove_reference<T>::type;
      reinterpret_cast<StorageType*>(&storage_)->~StorageType();
    } else {
      reinterpret_cast<E*>(&storage_)->~E();
    }
  }
  PP_ROE_DESTROY_END

  bool hasValue_;
  using StorageType = typename std::remove_reference<T>::type;
  typename std::aligned_union<0, StorageType, E>::type storage_;
};

template <typename E>
class ResultOrError<void, E> {
public:
  ResultOrError() : hasValue_(true) {}

  template <typename U = E, typename = typename std::enable_if<std::is_base_of<RoeErrorBase, U>::value>::type>
  ResultOrError(const E& err) : hasValue_(false) {
    new (&storage_) E(err);
  }

  template <typename U = E, typename = typename std::enable_if<std::is_base_of<RoeErrorBase, U>::value>::type>
  ResultOrError(E&& err) : hasValue_(false) {
    new (&storage_) E(std::move(err));
  }

  static ResultOrError error(const E& err) { return ResultOrError(ErrorTag{}, err); }

  static ResultOrError error(E&& err) { return ResultOrError(ErrorTag{}, std::move(err)); }

  ResultOrError(const ResultOrError& other) : hasValue_(other.hasValue_) {
    if (!hasValue_) {
      new (&storage_) E(*reinterpret_cast<const E*>(&other.storage_));
    }
  }

  // A moved-from result reads as success; its error is destroyed.
  ResultOrError(ResultOrError&& other) noexcept : hasValue_(other.hasValue_) {
    if (!hasValue_) {
      new (&storage_) E(std::move(*reinterpret_cast<E*>(&other.storage_)));
      other.destroy();
    }
  }

  ~ResultOrError() { destroy(); }

  // Copies first, so a copy that throws leaves this result as it was.
  ResultOrError& operator=(const ResultOrError& other) {
    if (this != &other) {
      ResultOrError copy(other);
      *this = std::move(copy);
    }
    return *this;
  }

  ResultOrError& operator=(ResultOrError&& other) noexcept {
    if (this != &other) {
      destroy();
      if (!other.hasValue_) {
        new (&storage_) E(std::move(*reinterpret_cast<E*>(&other.storage_)));
        hasValue_ = false;
        other.destroy();
      }
    }
    return *this;
  }

  bool isOk() const { return hasValue_; }
  bool isError() const { return !hasValue_; }
  explicit operator bool() const { return hasValue_; }

  const E& error() const {
    if (hasValue_) {
      throw std::runtime_error("Attempting to access error of success result");
    }
    return *reinterpret_cast<const E*>(&storage_);
  }

  E& error() {
    if (hasValue_) {
      throw std::runtime_error("Attempting to access error of success result");
    }
    return *reinterpret_cast<E*>(&storage_);
  }

private:
  struct ErrorTag {};

  // Builds the error in the constructor, so an error whose copy throws is never destroyed unbuilt.
  template <typename A>
  ResultOrError(ErrorTag, A&& err) : hasValue_(false) {
    new (&storage_) E(std::forward<A>(err));
  }

  // Destroys the error, if any; the result then reads as success.
  PP_ROE_DESTROY_BEGIN
  void destroy() {
    if (!hasValue_) {
      reinterpret_cast<E*>(&storage_)->~E();
      hasValue_ = true;
    }
  }
  PP_ROE_DESTROY_END

  bool hasValue_;
  typename std::aligned_union<0, E>::type storage_;
};

} // namespace pp

#undef PP_ROE_DESTROY_BEGIN
#undef PP_ROE_DESTROY_END

#endif // PP_COMMON_RESULT_OR_ERROR_H
