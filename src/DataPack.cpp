#include "DataPack.hpp"

#include "Package.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace addon {
namespace {

// A pack has eight sections: what it says about its types (types, the bases of them, their fields, all names), and then
// records, blocks (the objects and texts of one record), layouts (how many objects of which type are in a block), and
// the bytes of the blocks. 26Viewer explains it in docs/formats/blur.md.

enum class Holds : std::uint8_t { Value, Enum, Flags, Struct, Pointer, Record };
enum class Items : std::uint16_t { Objects, Pointers, Records };

struct Type {
    std::uint16_t name, fields, bases, kind, value, size;
};
struct Base {
    std::uint16_t type, offset;
};
struct Field {
    std::uint16_t name, type, offset;
    Holds holds;
    bool isList;
};
struct Record {
    std::uint32_t id;
    std::uint16_t type, block;
};
struct Block {
    std::uint32_t record, layouts, objects, texts;
};
struct Layout {
    std::uint16_t type, count;
    Items items;
};
static_assert(sizeof(Type) == 12 && sizeof(Base) == 4 && sizeof(Field) == 8 && sizeof(Record) == 8 && sizeof(Block) == 16 && sizeof(Layout) == 6);

constexpr std::uint32_t kMagic = 0x464C534B; // "KSLF"
constexpr std::uint32_t kVersion = 2;
constexpr std::size_t kHead = 0x48;
constexpr std::uint32_t kNothing = 0xFFFFFFFF;
constexpr std::uint16_t kElsewhere = 0xFFFF; ///< in place of a block: another pack has this record
constexpr std::uint16_t kText = 12;          ///< the value of a type that is a text

/// The packs of the game that have the parts of a car. What they say about their types is the same in every copy of the
/// game: its SHA-256, and which of the types are parts of a car. A pack that says something else is refused, so the
/// types can be trusted from there on.
struct Known {
    std::string_view hash;
    std::vector<std::uint16_t> parts;
};
const Known kKnown[] = {
    {"2c3dd40c5bfc82aab6b6caab8cdf352371531e0b5189dab408b81c8a9922af5c", {7, 8, 16, 19, 59, 73}}, // AmaxVehicle, AmaxWheelModel, VEH_Constraints, AmaxManufacturer, VEH_LightFlares, VEH_DamageSetup
    {"2c06176fdd5ba31d769fa3c6b0cea7285ab504bcd7c1eff69c14a025d9f8e4eb", {10}},           // Light_Object: a flare
    {"c63b8a1b9a41d32c74f8ead0247ccad05d2eaacd60f631fc195416cd731f936d", {1}},            // RP_CarDynamics
    {"d682311f62e3d6d0adf06584dce86455ff06071e5296e00494edcf53aaa3a3de", {0, 2, 3, 4, 5, 6, 7, 8, 9}}, // VEH_PaintJob, VEH_MaterialInstance, VEH_MaterialDefaults and the six kinds of VEH_Material
    {"025cf312877b47fbafc7e2162431dce3cf2bf5d20f227fa1d98322a409a3e46e", {1}},            // AudioEntityDef
    {"feb2f70455cba0abcd2a4070370e5c6b168169392877cd28fcb30fc563c4b0ff", {0, 2}},         // AudioObject, AudioEntityProxy
};

[[noreturn]] void damaged() { throw std::runtime_error("it is damaged"); }

template <class T>
T valueAt(std::span<const char> bytes, std::size_t place)
{
    if (place > bytes.size() || bytes.size() - place < sizeof(T))
        damaged();
    T value;
    std::memcpy(&value, bytes.data() + place, sizeof(T));
    return value;
}

class PackCheck {
public:
    explicit PackCheck(std::span<const char> pack) : m_pack(pack)
    {
        if (valueAt<std::uint32_t>(pack, 0) != kMagic || valueAt<std::uint32_t>(pack, 4) != kVersion || pack.size() < kHead)
            throw std::runtime_error("it isn't what its name says");
        m_types = section<Type>(0);
        m_bases = section<Base>(1);
        m_fields = section<Field>(2);
        std::vector<char> description;
        for (const std::span<const char> part : {bytesOf<Type>(0), bytesOf<Base>(1), bytesOf<Field>(2), bytesOf<char>(3)})
            description.insert(description.end(), part.begin(), part.end());
        const Hash hash = hashOf(description);
        std::string text;
        for (const std::uint8_t byte : hash)
            text += std::format("{:02x}", byte);
        const auto known = std::ranges::find(kKnown, text, &Known::hash);
        if (known == std::end(kKnown))
            throw std::runtime_error("it describes its data in another way than the game");
        m_parts = &known->parts;

        std::size_t field = 0, base = 0; // where the ones of a type start
        for (const Type& type : m_types) {
            m_firstField.push_back(field);
            m_firstBase.push_back(base);
            field += type.fields;
            base += type.bases;
        }
    }

    void run()
    {
        m_records = section<Record>(4);
        const std::vector<Block> blocks = section<Block>(5);
        const std::vector<Layout> layouts = section<Layout>(6);
        const std::span<const char> data = bytesOf<char>(7);
        for (const Record& record : m_records) {
            if (record.type >= m_types.size() || (record.block != kElsewhere && record.block >= blocks.size()))
                damaged();
            if (record.block != kElsewhere && std::ranges::find(*m_parts, record.type) == m_parts->end())
                throw std::runtime_error("it brings something that isn't a part of a car");
        }
        std::size_t layout = 0, place = 0;
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            const Block& block = blocks[i];
            if (block.record >= m_records.size() || m_records[block.record].block != i || block.layouts == 0 || block.layouts > layouts.size() - layout
                || block.objects > data.size() - place || block.texts > data.size() - place - block.objects)
                damaged();
            m_layouts = std::span(layouts).subspan(layout, block.layouts);
            m_objects = data.subspan(place, block.objects);
            m_texts = data.subspan(place + block.objects, block.texts);
            checkBlock(m_records[block.record].type);
            layout += block.layouts;
            place += std::size_t{block.objects} + block.texts;
        }
    }

private:
    template <class T>
    std::span<const char> bytesOf(std::size_t number) const
    {
        const std::size_t place = valueAt<std::uint32_t>(m_pack, 8 + 8 * number), count = valueAt<std::uint32_t>(m_pack, 12 + 8 * number);
        if (place > m_pack.size() || count > (m_pack.size() - place) / sizeof(T))
            damaged();
        return m_pack.subspan(place, count * sizeof(T));
    }

    template <class T>
    std::vector<T> section(std::size_t number) const
    {
        const std::span<const char> bytes = bytesOf<T>(number);
        std::vector<T> items(bytes.size() / sizeof(T));
        if (!items.empty())
            std::memcpy(items.data(), bytes.data(), bytes.size());
        return items;
    }

    // One block --------------------------------------------------------------------------------------

    void checkBlock(std::uint16_t type)
    {
        std::vector<std::size_t> starts;
        std::size_t place = 0;
        for (const Layout& layout : m_layouts) {
            if (layout.type >= m_types.size() || layout.items > Items::Records)
                damaged();
            place = (place + 3) & ~std::size_t{3};
            starts.push_back(place);
            place += layout.count * sizeOf(layout);
            if (place > m_objects.size())
                damaged();
        }
        if (m_layouts[0].type != type || m_layouts[0].items != Items::Objects || m_layouts[0].count != 1) // the record itself
            damaged();
        checkTexts();
        for (std::size_t i = 0; i < m_layouts.size(); ++i)
            for (std::size_t item = 0; item < m_layouts[i].count; ++item) {
                const std::size_t at = starts[i] + item * sizeOf(m_layouts[i]);
                switch (m_layouts[i].items) {
                case Items::Objects: checkObject(m_layouts[i].type, at); break;
                case Items::Pointers: checkPointer(m_layouts[i].type, at); break;
                case Items::Records: checkRecord(m_layouts[i].type, at); break;
                }
            }
    }

    std::size_t sizeOf(const Layout& layout) const { return layout.items == Items::Objects ? m_types[layout.type].size : sizeof(std::uint32_t); }

    void checkObject(std::uint16_t number, std::size_t at) const
    {
        const Type& type = m_types[number];
        const auto holds = static_cast<Holds>(type.kind); // the first four are the same
        if (holds != Holds::Struct) { // a list of numbers or texts
            checkValue(holds, type, at);
            return;
        }
        for (std::size_t i = 0; i < type.bases; ++i) {
            const Base& base = m_bases[m_firstBase[number] + i];
            checkObject(base.type, at + base.offset);
        }
        for (std::size_t i = 0; i < type.fields; ++i) {
            const Field& field = m_fields[m_firstField[number] + i];
            const std::size_t place = at + field.offset;
            if (field.isList)
                checkList(field, place);
            else
                switch (field.holds) {
                case Holds::Value:
                case Holds::Enum:
                case Holds::Flags: checkValue(field.holds, m_types[field.type], place); break;
                case Holds::Struct: checkObject(field.type, place); break;
                case Holds::Pointer: checkPointer(field.type, place); break;
                case Holds::Record: checkRecord(field.type, place); break;
                }
        }
    }

    void checkValue(Holds holds, const Type& type, std::size_t place) const
    {
        const bool isText = holds == Holds::Value && type.value == kText; // where it starts among the texts
        if ((isText && valueAt<std::uint32_t>(m_objects, place) >= m_texts.size()) || (holds == Holds::Enum && valueAt<std::uint32_t>(m_objects, place) >= type.fields))
            damaged();
    }

    /// A list says in which layout its items are, where it starts there, and how many they are.
    void checkList(const Field& field, std::size_t place) const
    {
        const auto count = valueAt<std::uint32_t>(m_objects, place + 4);
        if (count == 0)
            return;
        const Layout& layout = layoutAt(valueAt<std::uint16_t>(m_objects, place));
        const Items items = field.holds == Holds::Pointer ? Items::Pointers : field.holds == Holds::Record ? Items::Records : Items::Objects;
        const auto first = valueAt<std::uint16_t>(m_objects, place + 2);
        if (layout.items != items || layout.type != field.type || first > layout.count || count > std::uint32_t{layout.count} - first)
            damaged();
    }

    void checkPointer(std::uint16_t type, std::size_t place) const
    {
        if (valueAt<std::uint32_t>(m_objects, place) == kNothing)
            return;
        const Layout& layout = layoutAt(valueAt<std::uint16_t>(m_objects, place));
        if (layout.items != Items::Objects || !isA(layout.type, type) || valueAt<std::uint16_t>(m_objects, place + 2) >= layout.count)
            damaged();
    }

    void checkRecord(std::uint16_t type, std::size_t place) const
    {
        const auto number = valueAt<std::uint32_t>(m_objects, place);
        if (number != kNothing && (number >= m_records.size() || !isA(m_records[number].type, type)))
            damaged();
    }

    /// Names of files are among them. They must not lead anywhere else.
    void checkTexts() const
    {
        std::uint8_t key = 0xCC;
        for (std::size_t i = 0; i + 1 < m_texts.size(); ++i) { // the last byte always is the end of the last text
            const auto letter = static_cast<std::uint8_t>(key - (static_cast<std::uint8_t>(m_texts[i]) ^ 0xB3));
            key = static_cast<std::uint8_t>(key + letter - i);
            if ((letter != 0 && letter < ' ') || letter == '/' || letter == '\\' || letter == ':')
                throw std::runtime_error("it has a name that leads somewhere else");
        }
    }

    const Layout& layoutAt(std::size_t number) const
    {
        if (number >= m_layouts.size())
            damaged();
        return m_layouts[number];
    }

    bool isA(std::uint16_t type, std::uint16_t wanted) const
    {
        if (type == wanted)
            return true;
        for (std::size_t i = 0; i < m_types[type].bases; ++i)
            if (isA(m_bases[m_firstBase[type] + i].type, wanted))
                return true;
        return false;
    }

    std::span<const char> m_pack;
    std::vector<Type> m_types;
    std::vector<Base> m_bases;
    std::vector<Field> m_fields;
    std::vector<std::size_t> m_firstField, m_firstBase;
    const std::vector<std::uint16_t>* m_parts = nullptr;
    std::vector<Record> m_records;

    std::span<const Layout> m_layouts; // of the block that is being checked
    std::span<const char> m_objects, m_texts;
};

} // namespace

void checkDataPack(std::span<const char> pack) { PackCheck(pack).run(); }

} // namespace addon
