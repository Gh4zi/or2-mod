#include <SDL.h>
#include <filesystem>
#include <string>

int or2_linux_main(int argc, char** argv);

extern "C" DECLSPEC int SDL_main(int argc, char** argv) {
    const char* root = SDL_AndroidGetExternalStoragePath();
    if (!root || !*root) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Storage unavailable: %s", SDL_GetError());
        return 1;
    }
    const auto pc = std::filesystem::path(root) / "pc";
    std::error_code error;
    std::filesystem::create_directories(pc, error);
    if (error || !std::filesystem::is_regular_file(pc / "OR2006C2C.EXE", error)) {
        const auto message = "Copy your Steam game files, including OR2006C2C.EXE, into " + pc.string();
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "OR2-Mod", message.c_str(), nullptr);
        return 1;
    }
    return or2_linux_main(argc, argv);
}
