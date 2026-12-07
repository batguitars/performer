#include "SequencerApp.h"

#include "sim/Simulator.h"
#include "sim/frontend/Frontend.h"

#include <memory>
#include <string>
#include <iostream>

#ifndef __EMSCRIPTEN__
#include <SDL.h>
#include <unistd.h>

// The simulator loads its front panel, font and samples from "assets/"
// relative to the current directory (and keeps sdcard.iso there). If it is
// started elsewhere (e.g. from the executable's directory or a file manager),
// change to the nearest directory above the executable that has the assets.
static void findAssets() {
    if (access("assets/frontpanel.png", R_OK) == 0) {
        return;
    }
    char *base = SDL_GetBasePath();
    if (!base) {
        return;
    }
    std::string dir(base);
    SDL_free(base);
    while (!dir.empty()) {
        if (access((dir + "/assets/frontpanel.png").c_str(), R_OK) == 0) {
            if (chdir(dir.c_str()) == 0) {
                std::cerr << "Using assets in " << dir << std::endl;
            }
            return;
        }
        while (!dir.empty() && dir.back() == '/') {
            dir.pop_back();
        }
        auto pos = dir.find_last_of('/');
        if (pos == std::string::npos) {
            break;
        }
        dir.erase(pos);
    }
    std::cerr << "Simulator assets not found: start it from the build directory" << std::endl;
}
#endif

int main(int argc, char *argv[]) {
#ifndef __EMSCRIPTEN__
    findAssets();
#endif

    std::unique_ptr<SequencerApp> app;

    sim::Simulator sim({
        .create = [&] () {
            app.reset(new SequencerApp());
        },
        .destroy = [&] () {
            app.reset();
        },
        .update = [&] () {
            app->update();
        }
    });

    sim::Frontend frontend(sim);

    return frontend.main(argc, argv);
}
