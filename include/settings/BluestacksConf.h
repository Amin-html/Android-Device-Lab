#pragma once
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace adl::settings {

// Только чтение bluestacks.conf (строки вида key="value").
// В файле есть идентификаторы устройства: значения никогда не пишутся в журнал.
class BluestacksConf {
public:
    static BluestacksConf Parse(std::string_view text);
    static std::optional<BluestacksConf> Load(const std::filesystem::path& path,
                                              std::string* error = nullptr);

    std::optional<std::string> Get(const std::string& key) const;
    // Ключ bst.instance.<instance>.<key>
    std::optional<std::string> GetInstance(const std::string& instance, const std::string& key) const;
    std::optional<int> GetInstanceInt(const std::string& instance, const std::string& key) const;
    std::size_t Size() const { return m_values.size(); }

private:
    std::map<std::string, std::string> m_values;
};

}  // namespace adl::settings