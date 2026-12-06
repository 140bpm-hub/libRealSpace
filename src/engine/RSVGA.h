#pragma once
#include <vector>
#ifdef _WIN32
#include <Windows.h>
#endif
#ifndef __APPLE__
    #include <GL/gl.h>
#else
    #define GL_SILENCE_DEPRECATION
    #include <OpenGL/gl.h>
#endif

#include "../realspace/AssetManager.h"
#include "../realspace/RLEShape.h"
#include "../realspace/RSFont.h"
#include "RSScreen.h"
#include "Texture.h"
#include "FrameBuffer.h"

#define sgn(x) ((x<0)?-1:((x>0)?1:0))

struct VGAPalette;

class RSVGA{
private:
    int width;
    int height;
    VGAPalette palette;
    FrameBuffer* frameBuffer;
    uint32_t *upscaled_framebuffer{nullptr};
    uint32_t textureID;
    Texel data[320 * 200];
    inline static std::unique_ptr<RSVGA> s_instance{};
    void displayBuffer(uint32_t* buffer, int width, int height);
    RSScreen *Screen = &RSScreen::instance();

    // --- Widescreen Ambilight ---
    uint32_t sideTextureID{0};
    uint32_t *left_side_buffer{nullptr};
    uint32_t *right_side_buffer{nullptr};
    int side_buffer_w{0};
    int side_buffer_h{0};

    // --- HD cockpit ---
    // Video/hd_cockpit_scale: 0 = automatic (from the window height), 1 = off, n = fixed factor.
    int hd_cockpit_scale_cfg{0};
    std::vector<Texel> hd_data;

    // --- Vector HUD overlay (one frame) ---
    FrameBuffer *hud_overlay{nullptr};
    int hud_overlay_x{0};
    int hud_overlay_y{0};
    std::vector<float> hud_rgba;  // premultiplied HUD colour + alpha (HD size)
    std::vector<float> hud_glow;  // blurred copy for the glow
    std::vector<float> hud_tmp;
    void composeHudOverlay(Texel *dst, int dstW, int dstH, int scale, const Texel *lut);

public:
    bool upscale{false};
    bool wide_screen{false};
    // toggle ambilight widescreen fill
    bool widescreen_ambilight{true};
    // largeur d'échantillonnage sur les bords source (en px)
    int ambilight_sample_width{12};
    // rayon du flou horizontal
    int ambilight_blur_radius{4};
    // assombrissement des bandes (0.0 = noir, 1.0 = pleine intensité)
    float ambilight_intensity{0.55f};

    static RSVGA& getInstance() {
        if (!RSVGA::hasInstance()) {
            RSVGA::setInstance(std::make_unique<RSVGA>());
        }
        RSVGA& instance = RSVGA::instance();
        return instance;
    };
    static RSVGA& instance() {
        return *s_instance;
    }
    static void setInstance(std::unique_ptr<RSVGA> inst) {
        s_instance = std::move(inst);
    }
    static bool hasInstance() { return (bool)s_instance; }

    RSVGA();
    ~RSVGA();
    void init(int width, int height);
    // follow the window size (RSScreen::openScreen on resize)
    void resize(int newWidth, int newHeight) { this->width = newWidth; this->height = newHeight; }
    void activate(void);
    void setPalette(VGAPalette* newPalette);
    VGAPalette* getPalette(void);
    void vSync(void);
    void fadeOut(int steps = 10, int delayMs = 50);
    FrameBuffer* getFrameBuffer(void){ return frameBuffer;};
    // Factor of the HD shadow used by the 2D cockpit (1 = off).
    int cockpitHDScale(void) const;

    // Vector HUD: smooth outlines, anti-aliasing (2x2 supersampling) and glow.
    bool hud_vector{true};
    // Pixel-art filter (Scale2x/3x) for the enlarged cockpit art.
    bool cockpit_art_filter{true};
    float hud_glow_strength{0.35f};
    // Antialiasing factor of the HUD shadow, relative to the screen HD scale.
    int hudSupersampling(void) const { return this->hud_vector ? 2 : 1; }
    // Shows fb (with an HD shadow of hudSupersampling() x the screen scale) at
    // x, y (320x200 coordinates) behind every opaque pixel of the next vSync.
    void setHudOverlay(FrameBuffer *fb, int x, int y) { hud_overlay = fb; hud_overlay_x = x; hud_overlay_y = y; }

    void ajusterContraste(float facteur);
    void ajusterLuminosite(float facteur);
    void appliquerTeinte(uint8_t r, uint8_t g, uint8_t b, float intensite);
    void redistributionCouleurs();
    void restaurerPalette();
    void interpolerPalettes(VGAPalette* palette1, VGAPalette* palette2, float facteur);

    float contrastFactor = 1.0f;
    float brightnessFactor = 1.0f;
    uint8_t tintR = 0;
    uint8_t tintG = 0;
    uint8_t tintB = 0;
    float tintIntensity = 0.0f;
};