// First-person hands: the right arm for an empty main hand, or the held item, plus the offhand item on the left.
// Mirrors FirstPersonRenderer.renderItemInFirstPerson / renderArmFirstPerson / transformSideFirstPerson.
#include <algorithm>
#include <cmath>

#include "client/Game.hpp"

#include <raymath.h>
#include <rlgl.h>

#include "client/ItemIcons.hpp"
#include "client/MobRenderer.hpp"
#include "core/MathHelper.hpp"

namespace mc::client {

namespace {
constexpr float kPi = 3.14159265f;
}

void Game::drawHand(float alpha) {
    if (settings_.thirdPerson != 0 || dead_ || inventoryOpen_) return;
    const int w = GetScreenWidth(), h = GetScreenHeight();
    if (handRT_.id == 0 || handRT_.texture.width != w || handRT_.texture.height != h) {
        if (handRT_.id != 0) UnloadRenderTexture(handRT_);
        handRT_ = LoadRenderTexture(w, h);
    }
    const float swing = swinging_ ? std::min(1.0f, (static_cast<float>(swingTicks_) + alpha) / 6.0f) : 0.0f;
    // light at the player's head, like the mobs
    const int bx = math::floorInt(player_.x), bz = math::floorInt(player_.z), by = math::floorInt(player_.y + 1.0);
    const bool sky = by >= world_->surfaceHeight(bx, bz) - 1;
    const float bright = sky ? 0.25f + 0.75f * sky_.daylight : 0.35f;

    BeginTextureMode(handRT_);
    ClearBackground(BLANK);
    Camera3D cam{};
    cam.position = {0, 0, 0};
    cam.target = {0, 0, -1};
    cam.up = {0, 1, 0};
    cam.fovy = camera_.fovy;
    cam.projection = CAMERA_PERSPECTIVE;
    BeginMode3D(cam);

    // side: +1 main hand (right), -1 offhand (left). Vanilla mirrors the Y/Z rotations, the side translate and
    // the final -45° Y twist; the X swing rotation stays the same on both hands.
    auto drawSide = [&](const ItemStack& held, int side, float swIn) {
        const float s = static_cast<float>(side);
        const float sw = std::sqrt(swIn);
        const float f = std::sin(swIn * swIn * kPi);              // sin(swing^2 * pi)
        const float f1 = std::sin(sw * kPi);                      // sin(swing * pi)
        const float f3 = -0.4f * f1;                              // swing offsets
        const float f4 = 0.2f * std::sin(sw * kPi * 2.0f);
        const float f5 = -0.2f * std::sin(swIn * kPi);
        if (held.empty()) {
            if (side > 0) drawFirstPersonArm(swIn, 0.0f, bright);
            return;
        }
        if (icons::hasWorldModel(held.id)) {
            // A block (or builtin/entity item) is held as its real 3D model, like ItemRenderer.renderItem with the
            // firstperson_righthand transform of block/block: rotate y 45, scale 0.4.
            Matrix m = MatrixScale(0.4f, 0.4f, 0.4f);  // block/block display.firstperson_righthand
            m = MatrixMultiply(m, MatrixRotateY(45.0f * DEG2RAD));
            m = MatrixMultiply(m, MatrixRotateY(s * -45.0f * DEG2RAD));                                   // transformFirstPerson
            m = MatrixMultiply(m, MatrixRotateX(f1 * -80.0f * DEG2RAD));
            m = MatrixMultiply(m, MatrixRotateZ(s * f1 * -20.0f * DEG2RAD));
            m = MatrixMultiply(m, MatrixRotateY(s * (45.0f + f * -20.0f) * DEG2RAD));
            m = MatrixMultiply(m, MatrixTranslate(s * 0.56f, -0.52f, -0.72f));                            // transformSideFirstPerson
            m = MatrixMultiply(m, MatrixTranslate(f3, f4, f5));                                          // swing offset
            icons::worldModel(atlas_->texture(), held.id, m, bright);
        } else {
            Texture2D tex;
            Rectangle src;
            Color tint;
            bool pre;
            if (!icons::source(atlas_->texture(), held.id, tex, src, tint, pre)) return;
            const float W = static_cast<float>(tex.width), H = static_cast<float>(tex.height);
            const float u0 = src.x / W, u1 = (src.x + src.width) / W;
            const float vTop = (src.height < 0 ? src.y - src.height : src.y) / H, vBot = (src.height < 0 ? src.y : src.y + src.height) / H;
            rlDrawRenderBatchActive();
            rlPushMatrix();
            rlTranslatef(f3, f4, f5);                                                       // swing offset
            rlTranslatef(s * 0.56f, -0.52f, -0.72f);                                        // transformSideFirstPerson
            rlRotatef(s * (45.0f + f * -20.0f), 0, 1, 0);                                   // transformFirstPerson
            rlRotatef(s * f1 * -20.0f, 0, 0, 1);
            rlRotatef(f1 * -80.0f, 1, 0, 0);
            rlRotatef(s * -45.0f, 0, 1, 0);
            // display.firstperson_righthand of item/generated and item/handheld
            rlTranslatef(1.13f / 16, 3.2f / 16, 1.13f / 16);
            rlRotatef(-90.0f, 0, 1, 0);
            rlRotatef(25.0f, 0, 0, 1);
            rlScalef(0.68f, 0.68f, 0.68f);
            if (pre) BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
            else BeginBlendMode(BLEND_ALPHA);
            rlDisableBackfaceCulling();
            rlSetTexture(tex.id);
            rlBegin(RL_QUADS);
            const unsigned char c = static_cast<unsigned char>(std::clamp(bright, 0.0f, 1.0f) * 255);
            rlColor4ub(static_cast<unsigned char>(tint.r * c / 255), static_cast<unsigned char>(tint.g * c / 255), static_cast<unsigned char>(tint.b * c / 255), 255);
            const float p[4][2] = {{-0.5f, 0.5f}, {-0.5f, -0.5f}, {0.5f, -0.5f}, {0.5f, 0.5f}};
            const float uv[4][2] = {{u0, vTop}, {u0, vBot}, {u1, vBot}, {u1, vTop}};
            for (int i = 0; i < 4; ++i) { rlTexCoord2f(uv[i][0], uv[i][1]); rlVertex3f(p[i][0], p[i][1], 0.0f); }
            rlEnd();
            rlSetTexture(0);
            rlDrawRenderBatchActive();
            rlEnableBackfaceCulling();
            EndBlendMode();
            rlPopMatrix();
        }
    };

    drawSide(inv_[static_cast<size_t>(selected_)], 1, swing);
    drawSide(offhand_, -1, 0.0f);

    EndMode3D();
    EndTextureMode();
    DrawTextureRec(handRT_.texture, {0, 0, static_cast<float>(w), -static_cast<float>(h)}, {0, 0}, WHITE);
}

}  // namespace mc::client
