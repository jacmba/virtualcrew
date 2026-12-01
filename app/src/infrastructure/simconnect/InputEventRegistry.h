#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

#include <QString>
#include <QStringList>

namespace vc::infra {

/** The input events (the "B:" variables) of the loaded aircraft: name, hash, type and last known value */
class InputEventRegistry {
public:
    struct Entry {
        std::string name;
        std::uint64_t hash = 0;
        bool isNumber = true;  // false: string input event
        double value = std::numeric_limits<double>::quiet_NaN();
    };

    void clear();
    /** Adds or replaces an entry (the enumeration may arrive in several chunks) */
    void add(const std::string& name, std::uint64_t hash, bool isNumber);

    [[nodiscard]] bool empty() const { return entries_.empty(); }
    [[nodiscard]] const Entry* findByName(const std::string& name) const;
    [[nodiscard]] const Entry* findByHash(std::uint64_t hash) const;
    /** False if the hash is unknown */
    bool setValue(std::uint64_t hash, double value);

    /** Names sorted alphabetically */
    [[nodiscard]] QStringList names() const;
    /** One line per input event, sorted by name: "name<TAB>0xHASH<TAB>type<TAB>value" */
    [[nodiscard]] QString dump() const;

private:
    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> byName_;
    std::unordered_map<std::uint64_t, std::size_t> byHash_;
};

}  // namespace vc::infra
