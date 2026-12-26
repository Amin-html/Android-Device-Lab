#include "settings/AndroidDisplay.h"

#include <charconv>
#include <fstream>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "logging/Logger.h"

namespace adl::settings {
namespace {

using nlohmann::json;

std::optional<int> ToInt(const std::string& s) {
    int v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc() || ptr != s.data() + s.size()) {
        return std::nullopt;
    }
    return v;
}

DisplayResult Fail(std::string message, std::filesystem::path backup = {}) {
    logging::GetLogger()->error("Display settings: {}", message);
    DisplayResult r;
    r.error = std::move(message);
    r.backupFile = std::move(backup);
    return r;
}

std::string Validate(const DisplayRequest& r) {
    if (!r.size && !r.dpi && !r.rotation) {
        return "nothing to change";
    }
    if (r.size && (r.size->width < 240 || r.size->width > 7680 || r.size->height < 240 ||
                   r.size->height > 7680)) {
        return "screen size is out of range (240..7680)";
    }
    if (r.dpi && (*r.dpi < 72 || *r.dpi > 640)) {
        return "DPI is out of range (72..640)";
    }
    if (r.rotation && (*r.rotation < 0 || *r.rotation > 3)) {
        return "rotation must be 0..3";
    }
    return {};
}

template <typename T>
json Nullable(const std::optional<T>& v) {
    return v ? json(*v) : json(nullptr);
}

std::optional<int> IntField(const json& j, const char* key) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number_integer()) {
        return std::nullopt;
    }
    return it->get<int>();
}

}  // namespace

adb::AdbResult<DisplayState> ReadDisplayState(const adb::AdbClient& client,
                                              const std::string& serial) {
    adb::AdbResult<DisplayState> out;
    DisplayState state;

    const auto size = client.WmSizeRaw(serial);
    if (!size.Ok() || !adb::ParseWmSize(*size.value)) {
        out.error = "cannot read screen size: " + (size.Ok() ? std::string("unrecognized output") : size.error);
        return out;
    }
    if (size.value->find("Override size:") != std::string::npos) {
        state.size = adb::ParseWmSize(*size.value);
    }
    const auto density = client.WmDensityRaw(serial);
    if (!density.Ok() || !adb::ParseWmDensity(*density.value)) {
        out.error = "cannot read density: " + (density.Ok() ? std::string("unrecognized output") : density.error);
        return out;
    }
    if (density.value->find("Override density:") != std::string::npos) {
        state.dpi = adb::ParseWmDensity(*density.value);
    }
    for (const auto& [key, target] : {std::pair{"accelerometer_rotation", &state.autoRotate},
                                      std::pair{"user_rotation", &state.userRotation}}) {
        const auto value = client.GetSystemSetting(serial, key);
        if (!value.Ok()) {
            out.error = std::string("cannot read ") + key + ": " + value.error;
            return out;
        }
        *target = ToInt(*value.value);  // "null" = не задано
    }
    out.value = state;
    return out;
}

DisplayResult ApplyDisplay(const adb::AdbClient& client, const std::string& serial,
                           const DisplayRequest& request, const std::filesystem::path& backupDir,
                           const std::string& timestamp) {
    if (const auto problem = Validate(request); !problem.empty()) {
        return Fail(problem);
    }
    const auto before = ReadDisplayState(client, serial);
    if (!before.Ok()) {
        return Fail(before.error);
    }

    const DisplayState& s = *before.value;
    const json doc = {{"serial", serial},
                      {"width", s.size ? json(s.size->width) : json(nullptr)},
                      {"height", s.size ? json(s.size->height) : json(nullptr)},
                      {"dpi", Nullable(s.dpi)},
                      {"autoRotate", Nullable(s.autoRotate)},
                      {"userRotation", Nullable(s.userRotation)}};
    std::error_code ec;
    std::filesystem::create_directories(backupDir, ec);
    auto file = backupDir / ("android-display." + timestamp + ".json");
    for (int i = 1; std::filesystem::exists(file, ec); ++i) {
        file = backupDir / ("android-display." + timestamp + "-" + std::to_string(i) + ".json");
    }
    {
        std::ofstream out(file, std::ios::binary);
        out << doc.dump(2);
        out.close();
        if (!out) {
            return Fail("cannot write the backup file; nothing was changed");
        }
    }

    auto check = [&](const adb::AdbStatus& status) { return status.ok ? std::string() : status.error; };
    std::string error;
    if (request.size) {
        error = check(client.SetDisplaySize(serial, request.size));
    }
    if (error.empty() && request.dpi) {
        error = check(client.SetDensity(serial, request.dpi));
    }
    if (error.empty() && request.rotation) {
        error = check(client.PutSystemSetting(serial, "accelerometer_rotation", 0));
        if (error.empty()) {
            error = check(client.PutSystemSetting(serial, "user_rotation", *request.rotation));
        }
    }
    if (!error.empty()) {
        return Fail(error + " (some values may already be changed; restore from the backup)", file);
    }
    logging::GetLogger()->info("Android display settings applied to {}", serial);
    DisplayResult r;
    r.ok = true;
    r.backupFile = file;
    return r;
}

DisplayResult RestoreDisplay(const adb::AdbClient& client, const std::string& serial,
                             const std::filesystem::path& backupFile) {
    std::ifstream in(backupFile, std::ios::binary);
    if (!in) {
        return Fail("cannot open the backup file");
    }
    const json doc = json::parse(in, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || !doc.contains("serial") || !doc["serial"].is_string()) {
        return Fail("the backup file is damaged");
    }
    if (doc["serial"].get<std::string>() != serial) {
        return Fail("the backup belongs to another device");
    }
    std::optional<adb::ScreenSize> size;
    const auto width = IntField(doc, "width");
    const auto height = IntField(doc, "height");
    if (width && height) {
        size = adb::ScreenSize{*width, *height};
    }
    std::string error;
    auto run = [&](const adb::AdbStatus& status) {
        if (!status.ok && error.empty()) {
            error = status.error;
        }
    };
    run(client.SetDisplaySize(serial, size));
    run(client.SetDensity(serial, IntField(doc, "dpi")));
    if (const auto v = IntField(doc, "userRotation")) {
        run(client.PutSystemSetting(serial, "user_rotation", *v));
    }
    if (const auto v = IntField(doc, "autoRotate")) {
        run(client.PutSystemSetting(serial, "accelerometer_rotation", *v));
    }
    if (!error.empty()) {
        return Fail(error, backupFile);
    }
    DisplayResult r;
    r.ok = true;
    r.backupFile = backupFile;
    return r;
}

}  // namespace adl::settings
