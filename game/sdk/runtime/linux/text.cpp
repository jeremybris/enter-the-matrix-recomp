// LOCAL (ETM): text and boxes on a window without the renderer, with the letters of ImGui's own font
#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>

#include "linux/host.h"

namespace app::host {

struct Canvas::State {
    SDL_Window* window;
    ImFontAtlas atlas;
    ImFont* font = nullptr;
    unsigned char* pixels = nullptr;
    int atlas_w = 0, atlas_h = 0;
    int scale = 1;
};

Canvas::Canvas(SDL_Window* window) : s_(new State{window}) {
    s_->scale = std::max(1, int(std::lround(SDL_GetWindowDisplayScale(window))));
    s_->atlas.Flags |= ImFontAtlasFlags_NoMouseCursors;
    ImFontConfig config;
    config.SizePixels = 13.0f * float(s_->scale);
    s_->font = s_->atlas.AddFontDefault(&config);
    s_->atlas.GetTexDataAsAlpha8(&s_->pixels, &s_->atlas_w, &s_->atlas_h);
}
Canvas::~Canvas() { delete s_; }

int Canvas::Width() const {
    SDL_Surface* s = SDL_GetWindowSurface(s_->window);
    return s ? s->w : 0;
}
int Canvas::Height() const {
    SDL_Surface* s = SDL_GetWindowSurface(s_->window);
    return s ? s->h : 0;
}
int Canvas::LineHeight() const { return 13 * s_->scale; }

void Canvas::Fill(int x, int y, int w, int h, Colour c) {
    if (SDL_Surface* s = SDL_GetWindowSurface(s_->window)) {
        const SDL_Rect r{x, y, w, h};
        SDL_FillSurfaceRect(s, &r, SDL_MapSurfaceRGB(s, c.r, c.g, c.b));
    }
}

int Canvas::TextWidth(const std::string& text) const {
    float w = 0;
    for (char c : text) w += s_->font->GetCharAdvance(ImWchar(uint8_t(c)));
    return int(w);
}

void Canvas::Text(int x, int y, const std::string& text, Colour colour) {
    SDL_Surface* s = SDL_GetWindowSurface(s_->window);
    if (!s) return;
    float at = float(x);
    for (char c : text) {
        const ImFontGlyph* g = s_->font->FindGlyph(ImWchar(uint8_t(c)));
        if (!g) continue;
        const int u = int(std::lround(g->U0 * float(s_->atlas_w))), v = int(std::lround(g->V0 * float(s_->atlas_h)));
        const int w = int(std::lround(g->X1 - g->X0)), h = int(std::lround(g->Y1 - g->Y0));
        const int left = int(std::lround(at + g->X0)), top = y + int(std::lround(g->Y0));
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                const int px = left + i, py = top + j;
                if (px < 0 || py < 0 || px >= s->w || py >= s->h || u + i >= s_->atlas_w || v + j >= s_->atlas_h) continue;
                const unsigned a = s_->pixels[size_t(v + j) * size_t(s_->atlas_w) + size_t(u + i)];
                if (!a) continue;
                Uint8 r = 0, gr = 0, b = 0, al = 0;
                SDL_ReadSurfacePixel(s, px, py, &r, &gr, &b, &al);
                auto mix = [a](Uint8 under, unsigned char over) { return Uint8((under * (255 - a) + over * a) / 255); };
                SDL_WriteSurfacePixel(s, px, py, mix(r, colour.r), mix(gr, colour.g), mix(b, colour.b), 255);
            }
        at += g->AdvanceX;
    }
}

void Canvas::Show() { SDL_UpdateWindowSurface(s_->window); }

}  // namespace app::host
