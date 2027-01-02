// Android's entry point.
//
// app_shell owns main() and WinMain() on the desktops, but not this one:
// NativeActivity starts android_main() and hands it the android_app* that only
// this function ever sees — which is why AndroidHost is INJECTED here rather
// than manufactured by make_host() (see streamer_app.hh's g_injected_host).
//
// app_shell's own docs say this file should be about six lines. It is longer,
// and every extra line is streamer's rather than the shell's: on this platform
// nothing can come from the environment, so where the library goes, which
// certificates exist and what language to speak all have to be settled before
// the app reads its first file. That is application knowledge, and it belongs
// on this side of the seam.

#include "streamer_app.hh"

#include "android_host.hh"     // app_shell
#include "activity_bridge.hh"  // app_shell: external_storage_root()

#include "config.hh"
#include "i18n.hh"
#include "service_factory.hh"

#include <android/asset_manager.h>
#include <android/configuration.h>
#include <android/log.h>
#include <android_native_app_glue.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "streamer", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "streamer", __VA_ARGS__)

namespace {

// Copies a packaged asset out of the APK onto the filesystem.
//
// Needed because some consumers of a file want a PATH, not a stream: libcurl
// takes a CA bundle by filename and has no way to be handed bytes. Assets
// inside an APK are not files — they live compressed inside the archive — so
// the only way to give curl a path is to write one.
bool extract_asset(AAssetManager* mgr, const char* name,
                   const std::filesystem::path& dest) {
    if (!mgr) return false;
    std::error_code ec;
    if (std::filesystem::exists(dest, ec)) return true;   // already unpacked

    AAsset* a = AAssetManager_open(mgr, name, AASSET_MODE_BUFFER);
    if (!a) return false;
    const void* buf = AAsset_getBuffer(a);
    const off_t  len = AAsset_getLength(a);
    bool ok = false;
    if (buf && len > 0) {
        if (FILE* f = std::fopen(dest.c_str(), "wb")) {
            ok = std::fwrite(buf, 1, (size_t)len, f) == (size_t)len;
            std::fclose(f);
        }
    }
    AAsset_close(a);
    return ok;
}

// Best-effort one-time move of an installation that predates the shared
// "home" folder: old Android config files lived in internalDataPath and the
// library lived under <external>/Music/streamer. New installs have neither, so
// this is a no-op there. Every step ignores errors (storage permission may not
// be granted yet on a fresh first run).
void migrate_legacy_storage(const std::filesystem::path& internal,
                            const std::filesystem::path& external,
                            const std::filesystem::path& home,
                            const std::filesystem::path& config_dir,
                            const std::filesystem::path& downloads) {
    namespace fs = std::filesystem;
    const fs::path old_downloads = external / "Music" / "streamer";
    std::error_code ec;

    for (const char* name : {"config.toml", "history.db", "recent_searches.txt",
                             "accounts-export.toml"}) {
        const fs::path src = internal / name;
        const fs::path dst = config_dir / name;
        std::error_code fec;
        if (!fs::exists(src, fec) || fs::exists(dst, fec)) continue;
        fs::create_directories(config_dir, fec);
        if (std::string(name) == "config.toml") {
            std::ifstream in(src, std::ios::binary);
            if (!in) continue;
            std::string text((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
            if (old_downloads != downloads) {
                const std::string old_s = old_downloads.generic_string();
                const std::string new_s = downloads.generic_string();
                size_t pos = 0;
                while ((pos = text.find(old_s, pos)) != std::string::npos) {
                    text.replace(pos, old_s.size(), new_s);
                    pos += new_s.size();
                }
            }
            std::ofstream out(dst, std::ios::binary | std::ios::trunc);
            if (out) out.write(text.data(), static_cast<std::streamsize>(text.size()));
        } else {
            fs::copy_file(src, dst, fs::copy_options::skip_existing, fec);
        }
    }

    if (old_downloads == downloads || !fs::exists(old_downloads, ec)) return;
    if (!fs::exists(downloads, ec)) {
        fs::create_directories(home, ec);
        fs::rename(old_downloads, downloads, ec);
        if (!ec) return;
    }
    if (fs::is_directory(downloads, ec) && fs::is_empty(downloads, ec)) {
        fs::remove(downloads, ec);
        fs::rename(old_downloads, downloads, ec);
        if (!ec) return;
    }
    // Destination already has content: move entries that do not collide.
    if (fs::is_directory(old_downloads, ec) && fs::is_directory(downloads, ec)) {
        for (const auto& entry : fs::directory_iterator(old_downloads, ec)) {
            if (ec) break;
            const fs::path dst = downloads / entry.path().filename();
            std::error_code e2;
            if (!fs::exists(dst, e2)) {
                fs::rename(entry.path(), dst, e2);
                if (e2) continue;
            }
        }
    }
}

} // namespace

extern "C" void android_main(android_app* app) {
    // FIRST, before anything can print: the host's constructor installs the
    // stdout/stderr redirect into logcat. Without it every diagnostic this
    // process produces goes to /dev/null — which is how an HTTP 401 and a
    // read-only download directory both stayed invisible for a whole session.
    AndroidHost host(app);

    const std::filesystem::path internal = app->activity->internalDataPath;

    // Shared external storage, never SAF: the catalog, the backup and the
    // downloader all walk the tree with std::filesystem, and a content:// URI
    // is not a path. Needs MANAGE_EXTERNAL_STORAGE, which app_shell asks for
    // once (os/storage_permission.cc).
    //
    // Everything Streamer owns lives in <external>/home, alongside the normal
    // Android Download/Music/Documents folders. Inside it mirrors a Linux home:
    //   home/.config/streamer/{config.toml,history.db,recent_searches.txt,accounts-export.toml}
    //   home/Music/{streamer-library.json,<COUNTRY>/artist.../release...,.streamer/library.db}
    //   home/streamer-backup.db, home/streamer-library.txt
    std::string external = activity::external_storage_root();
    if (external.empty()) external = "/storage/emulated/0";
    const std::filesystem::path external_root(external);
    const std::filesystem::path home = external_root / "home";
    const std::filesystem::path config_dir = home / ".config" / "streamer";
    const std::filesystem::path downloads = home / "Music";

    // Upgrade an older install (private config + Music/streamer library) once.
    migrate_legacy_storage(internal, external_root, home, config_dir, downloads);
    {
        std::error_code ec;
        std::filesystem::create_directories(home, ec);
        std::filesystem::create_directories(config_dir, ec);
        std::filesystem::create_directories(downloads, ec);
    }
    config::set_platform_dirs(config_dir, downloads, home);

    // No system trust store is readable by an app here, and libcurl is built
    // with CURL_CA_BUNDLE=none, so without this EVERY https request fails
    // verification — login, search and download alike.
    const std::filesystem::path ca = internal / "cacert.pem";
    if (extract_asset(app->activity->assetManager, "cacert.pem", ca))
        qobuz::set_ca_bundle_path(ca.string());
    else
        LOGE("no CA bundle -- every HTTPS request will fail verification");

    // getenv("LANG") does not exist on Android; AConfiguration does, and needs
    // no JNI. It goes in through the same door an explicit config.toml
    // `language` would, so the setting still wins.
    char lang[3] = {0, 0, 0};
    if (app->config) AConfiguration_getLanguage(app->config, lang);
    i18n::init(std::string(lang, std::strlen(lang)));

    LOGI("home=%s config=%s downloads=%s lang=%s", home.c_str(), config_dir.c_str(),
         downloads.c_str(), lang);

    // The host exists but has not been initialised; app_shell_main() does
    // that, because the order (init, then create the Renderer, then loop) is
    // identical on all three platforms and is written down exactly once.
    g_injected_host = &host;

    // argc = 0: an app launched by an Intent has no command line. What it was
    // launched WITH, if anything, arrives through Host::launchArgument().
    app_shell_main(0, nullptr);

    // Returning from android_main ends the process, and the glue expects the
    // activity to have been finished by then.
    ANativeActivity_finish(app->activity);
}
