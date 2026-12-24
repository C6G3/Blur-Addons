#pragma once
// Puts numbers and texts into a block of bytes and takes them out again, for what goes from PC to PC. Numbers have the
// order that PCs use, lowest byte first.

#include <cstddef>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace addon {

class ByteWriter {
public:
    template <class T>
        requires std::is_trivially_copyable_v<T>
    void put(const T& value)
    {
        putBytes({reinterpret_cast<const char*>(&value), sizeof(value)});
    }

    void putBytes(std::span<const char> bytes) { m_bytes.insert(m_bytes.end(), bytes.begin(), bytes.end()); }

    /// Its length first.
    void putText(const std::string& text)
    {
        put(static_cast<std::uint32_t>(text.size()));
        putBytes(text);
    }

    const std::vector<char>& bytes() const { return m_bytes; }
    std::vector<char> take() { return std::move(m_bytes); }

private:
    std::vector<char> m_bytes;
};

/// Throws std::runtime_error when there is less than what is asked for: the bytes can come from anywhere.
class ByteReader {
public:
    explicit ByteReader(std::span<const char> bytes) : m_rest(bytes) {}

    template <class T>
        requires std::is_trivially_copyable_v<T>
    T get()
    {
        T value;
        std::memcpy(&value, getBytes(sizeof(T)).data(), sizeof(T));
        return value;
    }

    std::span<const char> getBytes(std::size_t count)
    {
        if (count > m_rest.size())
            throw std::runtime_error("it is cut off");
        const std::span<const char> part = m_rest.first(count);
        m_rest = m_rest.subspan(count);
        return part;
    }

    std::string getText()
    {
        const std::span<const char> bytes = getBytes(get<std::uint32_t>());
        return {bytes.begin(), bytes.end()};
    }

    std::span<const char> rest() const { return m_rest; }

private:
    std::span<const char> m_rest;
};

} // namespace addon
