#pragma once

#include <memory>
#include <utility>

namespace OpenApoc
{
template <class T> using sp = std::shared_ptr<T>;
template <class T> using up = std::unique_ptr<T>;
template <typename T, typename... Args> sp<T> mksp(Args &&...args)
{
	return std::make_shared<T>(std::forward<Args>(args)...);
}
template <typename T, typename... Args> up<T> mkup(Args &&...args)
{
	return std::make_unique<T>(std::forward<Args>(args)...);
}
} // namespace OpenApoc
