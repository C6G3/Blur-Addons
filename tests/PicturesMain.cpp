// pictures_test: puts files with pictures (.bpr) together and tries damaged ones. Needs no Blur; blur_packs then has the
// game itself read the result.
//
//   pictures_test <an empty folder>

#include "Bytes.hpp"
#include "Pictures.hpp"

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace addon;

namespace {

int g_failures = 0;

void check(bool good, const std::string& what)
{
    std::printf("%s  %s\n", good ? "ok  " : "FAIL", what.c_str());
    g_failures += good ? 0 : 1;
}

/// A picture with one level, all of it in one colour.
struct Picture {
    std::string name;
    std::uint16_t width, height;
    char colour;

    bool operator==(const Picture&) const = default;
};

constexpr std::size_t kHead = 20, kRecord = 28;

/// A file with them, the way tools/menu_files.py writes it.
std::vector<char> fileWith(const std::vector<Picture>& pictures)
{
    ByteWriter records, names, pixels, file;
    for (const Picture& picture : pictures) {
        const std::vector<char> content(std::size_t{picture.width} * picture.height * 4, picture.colour);
        records.put(static_cast<std::uint16_t>(&picture == &pictures.back() ? 0 : kRecord));
        records.put(static_cast<std::uint16_t>(names.bytes().size()));
        records.put(static_cast<std::uint32_t>(pixels.bytes().size()));
        records.put(std::uint32_t{1});
        records.put(static_cast<std::uint32_t>(content.size()));
        records.put(std::uint32_t{0});
        for (const std::uint16_t number : {std::uint16_t{6}, std::uint16_t{1}, picture.width, picture.height})
            records.put(number);
        names.putBytes({picture.name.c_str(), picture.name.size() + 1});
        pixels.putBytes(content);
    }
    file.putBytes({"2RZB\3\2", 6});
    file.put(static_cast<std::uint16_t>(records.bytes().size() + names.bytes().size()));
    file.put(static_cast<std::uint32_t>(records.bytes().size()));
    file.put(static_cast<std::uint32_t>(pixels.bytes().size()));
    file.put(std::uint32_t{0});
    file.putBytes(records.bytes());
    file.putBytes(names.bytes());
    file.putBytes(pixels.bytes());
    return file.take();
}

/// What is in such a file.
std::vector<Picture> picturesIn(const std::vector<char>& file)
{
    const auto number = [&](std::size_t place) { return static_cast<std::uint16_t>(static_cast<unsigned char>(file.at(place)) | static_cast<unsigned char>(file.at(place + 1)) << 8); };
    const std::size_t names = kHead + number(8), pixels = kHead + number(6);
    std::vector<Picture> pictures;
    for (std::size_t place = kHead, next = 1; next != 0; place += next) {
        next = number(place);
        const std::size_t start = pixels + number(place + 4) + (std::size_t{number(place + 6)} << 16);
        const std::uint16_t width = number(place + 24), height = number(place + 26);
        const bool oneColour = std::string(&file.at(start), std::size_t{width} * height * 4) == std::string(std::size_t{width} * height * 4, file.at(start));
        pictures.push_back({&file.at(names + number(place + 2)), width, height, oneColour ? file.at(start) : '?'});
    }
    return pictures;
}

std::string problemWith(const std::vector<char>& file)
{
    try {
        PictureFile pictures;
        pictures.add(file);
        return "";
    } catch (const std::exception& error) {
        return error.what();
    }
}

void run(const std::filesystem::path& folder)
{
    const std::vector<Picture> first = {{"chiron", 64, 64, 'a'}, {"man_chiron", 32, 16, 'b'}}, second = {{"viper", 16, 32, 'c'}}, third = {{"mini", 1, 1, 'd'}, {"jeep", 8, 4, 'e'}};
    PictureFile together;
    check(together.add(fileWith(first)) && together.add(fileWith(second)) && together.add(fileWith(third)) && together.count() == 5, "three files go into one");
    together.write(folder / "together.bpr");
    std::ifstream in(folder / "together.bpr", std::ios::binary);
    std::vector<Picture> expected = first;
    expected.insert(expected.end(), second.begin(), second.end());
    expected.insert(expected.end(), third.begin(), third.end());
    const std::vector<char> written{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    check(picturesIn(written) == expected, "with every name, size and colour");
    PictureFile again;
    check(again.add(written) && again.count() == 5, "which is a file with pictures itself");

    // A picture has 11 bits for its place in a file, the names and records of all have 16 bits.
    PictureFile many;
    int count = 0;
    while (many.add(fileWith({{"p", 4, 4, 'x'}})))
        ++count;
    check(count == 2048, std::format("{} pictures fit into one file", count));
    PictureFile wordy;
    for (count = 0; wordy.add(fileWith({{std::string(99, 'n'), 4, 4, 'x'}}));)
        ++count;
    check(count == 0xFFFF / 128, std::format("{} with long names", count));
    PictureFile large;
    for (count = 0; large.add(fileWith({{"p", 1024, 1024, 'x'}}));)
        ++count;
    check(count == 12, std::format("{} with 4 MB each", count));
    PictureFile huge;
    check(huge.add(fileWith({{"p", 4096, 4096, 'x'}})) && !huge.add(fileWith({{"p", 1, 1, 'x'}})), "a larger one gets a file for itself");

    const std::vector<char> good = fileWith(first);
    const auto changed = [&](std::size_t place, char value) {
        std::vector<char> file = good;
        file.at(place) = value;
        return file;
    };
    check(problemWith(good).empty(), "a good file has no problem");
    check(!problemWith({}).empty() && !problemWith({good.begin(), good.begin() + 30}).empty() && !problemWith({good.begin(), good.end() - 1}).empty(), "one that is cut off does: " + problemWith({good.begin(), good.end() - 1}));
    check(!problemWith(changed(0, 'X')).empty(), "so does another kind of file: " + problemWith(changed(0, 'X')));
    const std::pair<std::size_t, const char*> places[] = {{8, "where the names start"}, {kHead, "the size of a record"}, {kHead + 3, "the place of a name"}, {kHead + 7, "the place of a picture"},
                                                          {kHead + 8, "its kind"}, {kHead + 20, "its format"}, {kHead + 23, "its levels"}, {kHead + 27, "its height"}};
    for (const auto& [place, what] : places)
        check(!problemWith(changed(place, 0x55)).empty(), std::format("a wrong value is noticed: {}", what));
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::puts("pictures_test <an empty folder>");
        return 2;
    }
    try {
        run(argv[1]);
    } catch (const std::exception& error) {
        check(false, error.what());
    }
    std::printf("\n%s: %d failed\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
