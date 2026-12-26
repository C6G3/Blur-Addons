// Passes on what an add-on says about the cameras of BlurAdvancedCamera, into an ini that is only there for this.

#include "Camera.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace {

int g_failed = 0;

void check(bool good, const char* what)
{
    std::printf("%s  %s\n", good ? "ok    " : "WRONG ", what);
    if (!good)
        ++g_failed;
}

std::string textOf(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    return {std::istreambuf_iterator<char>(stream), {}};
}

bool has(const std::filesystem::path& file, const char* line) { return textOf(file).find(line) != std::string::npos; }

} // namespace

int main()
{
    const std::filesystem::path ini = std::filesystem::temp_directory_path() / "BlurAddOnsCameraTest.ini";
    std::ofstream(ini) << "[Views]\nKey=C\n[Car 1824408423]\nName=my car\nInterior=0.3 0 0\n";
    const int cars[] = {1824408423, -5};

    addon::tellCamera(ini, "StandIn=Koenigsegg_CCXR_Stock\n", "chiron", cars);
    check(textOf(ini) == "[Views]\nKey=C\n[Car 1824408423]\nName=my car\nInterior=0.3 0 0\n", "an add-on without a word about cameras changes nothing");

    addon::tellCamera(ini, "; The seat\n[Car]\nInterior = 0.00 0.05 0.10\nFar=1.80 0.20\n", "chiron", cars);
    check(has(ini, "AddOnInterior=0.00 0.05 0.10") && has(ini, "AddOnFar=1.80 0.20"), "its places get into the ini");
    check(has(ini, "\nInterior=0.3 0 0") && has(ini, "Name=my car"), "what the player has moved himself stays");
    check(has(ini, "[Car 4294967291]\nAddOnInterior=0.00 0.05 0.10\nName=chiron"), "every car of the add-on gets them, with a name");

    addon::tellCamera(ini, "Interior=0.00 0.07 0.12\n", "chiron", cars);
    check(has(ini, "AddOnInterior=0.00 0.07 0.12") && !has(ini, "0.05 0.10") && !has(ini, "AddOnFar"), "a newer version of the add-on changes them");
    addon::tellCamera(ini, "Share=1\nCameraInterior=0.00 0.08 0.13\n", "chiron", cars);
    check(has(ini, "AddOnInterior=0.00 0.08 0.13"), "the lines in an addon.ini for 0.10.3 count, too");
    addon::tellCamera(ini, "Interior=0.00 0.07 0.12\n", "chiron", cars);

    addon::tellCamera(ini, "Interior=in front of the wheel\n", "chiron", cars);
    check(has(ini, "AddOnInterior=0.00 0.07 0.12") && !has(ini, "wheel"), "words are left out");

    const std::string name = std::filesystem::path(L"Citro\u00EBn").string();
    const int another[] = {77};
    addon::tellCamera(ini, "Close=0.70 0.00\n", name, another);
    check(has(ini, ("[Car 77]\nAddOnClose=0.70 0.00\nName=" + name + "\n").c_str()), "a name keeps its special letters");

    check(addon::cameraSettings().empty(), "without BlurAdvancedCamera there is no such file");
    addon::tellCamera({}, "Interior=0.00 0.05 0.10\n", "chiron", cars);

    std::filesystem::remove(ini);
    std::printf(g_failed == 0 ? "\nEverything works.\n" : "\n%d things are wrong.\n", g_failed);
    return g_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
