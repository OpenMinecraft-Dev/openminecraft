#ifndef OM_UTIL_RESULT_HPP
#define OM_UTIL_RESULT_HPP

#include <utility>
#include <type_traits>

namespace openminecraft::util
{
enum OMResultType
{
    Ok,
    Err
};

template <typename R, typename E> class OMResult
{
  public:
    static auto ok(R result) -> OMResult
    {
        OMResult r(Ok);
        r.result = std::move(result);
        return r;
    }

    static auto err(E error) -> OMResult
    {
        OMResult r(Err);
        r.error = std::move(error);
        return r;
    }

    auto unwrap() const -> R
    {
        return result;
    }
    auto unwrap_err() const -> E
    {
        return error;
    }

    const OMResultType type;

    ~OMResult() = default;

    template <typename T>
    OMResult(T &&r, std::enable_if_t<std::is_constructible_v<R, T> && !std::is_same_v<std::decay_t<T>, OMResult> &&
                                         !std::is_constructible_v<E, std::decay_t<T>>,
                                     int> = 0)
        : type(Ok), result(std::forward<T>(r))
    {
    }

    template <typename T>
    OMResult(T &&e, std::enable_if_t<std::is_constructible_v<E, T> && !std::is_same_v<std::decay_t<T>, OMResult> &&
                                         !std::is_constructible_v<R, std::decay_t<T>>,
                                     int> = 0)
        : type(Err), error(std::forward<T>(e))
    {
    }

    OMResult(const OMResult &other) : type(other.type)
    {
        if (type == Ok)
            result = other.result;
        else
            error = other.error;
    }

  private:
    OMResult(OMResultType t) : type(t)
    {
    }

    R result;
    E error;
};
} // namespace openminecraft::util

#endif