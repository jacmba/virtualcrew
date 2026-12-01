#include "InputEventRegistry.h"

#include <algorithm>
#include <cmath>

namespace vc::infra {

void InputEventRegistry::clear() {
    entries_.clear();
    byName_.clear();
    byHash_.clear();
}

void InputEventRegistry::add(const std::string& name, std::uint64_t hash, bool isNumber) {
    if (const auto it = byHash_.find(hash); it != byHash_.end()) {
        entries_[it->second].isNumber = isNumber;
        return;
    }
    byName_[name] = entries_.size();
    byHash_[hash] = entries_.size();
    entries_.push_back({name, hash, isNumber, std::numeric_limits<double>::quiet_NaN()});
}

const InputEventRegistry::Entry* InputEventRegistry::findByName(const std::string& name) const {
    const auto it = byName_.find(name);
    return it == byName_.end() ? nullptr : &entries_[it->second];
}

const InputEventRegistry::Entry* InputEventRegistry::findByHash(std::uint64_t hash) const {
    const auto it = byHash_.find(hash);
    return it == byHash_.end() ? nullptr : &entries_[it->second];
}

bool InputEventRegistry::setValue(std::uint64_t hash, double value) {
    const auto it = byHash_.find(hash);
    if (it == byHash_.end()) {
        return false;
    }
    entries_[it->second].value = value;
    return true;
}

QStringList InputEventRegistry::names() const {
    QStringList result;
    result.reserve(static_cast<qsizetype>(entries_.size()));
    for (const auto& entry : entries_) {
        result.append(QString::fromStdString(entry.name));
    }
    result.sort();
    return result;
}

QString InputEventRegistry::dump() const {
    std::vector<const Entry*> sorted;
    sorted.reserve(entries_.size());
    for (const auto& entry : entries_) {
        sorted.push_back(&entry);
    }
    std::sort(sorted.begin(), sorted.end(), [](const Entry* a, const Entry* b) { return a->name < b->name; });

    QString text;
    for (const Entry* entry : sorted) {
        const QString value = entry->isNumber && !std::isnan(entry->value) ? QString::number(entry->value, 'g', 10)
                                                                           : QStringLiteral("?");
        text += QStringLiteral("%1\t0x%2\t%3\t%4\n")
                    .arg(QString::fromStdString(entry->name), QString::number(entry->hash, 16).rightJustified(16, u'0'),
                         entry->isNumber ? QStringLiteral("number") : QStringLiteral("string"), value);
    }
    return text;
}

}  // namespace vc::infra
