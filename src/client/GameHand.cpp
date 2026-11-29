// First-person hand: the right arm for an empty hand, or the held item's icon, with vanilla's swing animation
// (FirstPersonRenderer.renderItemInFirstPerson / renderArmFirstPerson).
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
    const ItemStack& held = inv_[static_cast<size_t>(selected_)];

    BeginTextureMode(handRT_);
    ClearBackground(BLANK);
    Camera3D cam{};
    cam.position = {0, 0, 0};
    cam.target = {0, 0, -1};
    cam.up = {0, 1, 0};
    cam.fovy = camera_.fovy;
    cam.projection = CAMERA_PERSPECTIVE;
    BeginMode3D(cam);
    if (held.empty()) {
        drawFirstPersonArm(swing, 0.0f, bright);
    } else if (icons::hasWorldModel(held.id)) {
        // A block (or builtin/entity item) is held as its real 3D model, like ItemRenderer.renderItem with the
        // firstperson_righthand transform of block/block: rotate y 45, scale 0.4.
        const float sw = std::sqrt(swing);
        // raylib composes v * M with the leftmost factor applied first: model scale, then the display transform,
        // then the hand transform (the reverse of the rlgl call order in the flat-item path).
        Matrix m = MatrixScale(0.4f, 0.4f, 0.4f);  // block/block display.firstperson_righthand
        m = MatrixMultiply(m, MatrixRotateY(45.0f * DEG2RAD));
        m = MatrixMultiply(m, MatrixRotateY(-45.0f * DEG2RAD));  // transformFirstPerson
        m = MatrixMultiply(m, MatrixRotateX(std::sin(sw * kPi) * -80.0f * DEG2RAD));
        m = MatrixMultiply(m, MatrixRotateZ(std::sin(sw * kPi) * -20.0f * DEG2RAD));
        m = MatrixMultiply(m, MatrixRotateY((45.0f + std::sin(swing * swing * kPi) * -20.0f) * DEG2RAD));
        m = MatrixMultiply(m, MatrixTranslate(0.56f, -0.52f, -0.72f));  // transformSideFirstPerson
        m = MatrixMultiply(m, MatrixTranslate(-0.4f * std::sin(sw * kPi), 0.2f * std::sin(sw * kPi * 2.0f), -0.2f * std::sin(swing * kPi)));  // swing offset
        icons::worldModel(atlas_->texture(), held.id, m, bright);
    } else {
        Texture2D tex;
        Rectangle src;
        Color tint;
        bool pre;
        const bool okIcon = icons::source(atlas_->texture(), held.id, tex, src, tint, pre);
        if (okIcon) {
            const float W = static_cast<float>(tex.width), H = static_cast<float>(tex.height);
            const float u0 = src.x / W, u1 = (src.x + src.width) / W;
            const float vTop = (src.height < 0 ? src.y - src.height : src.y) / H, vBot = (src.height < 0 ? src.y : src.y + src.height) / H;
            const float sw = std::sqrt(swing);
            rlDrawRenderBatchActive();
            rlPushMatrix();
            rlTranslatef(-0.4f * std::sin(sw * kPi), 0.2f * std::sin(sw * kPi * 2.0f), -0.2f * std::sin(swing * kPi));  // swing offset
            rlTranslatef(0.56f, -0.52f, -0.72f);                                                                       // transformSideFirstPerson
            rlRotatef(45.0f + std::sin(swing * swing * kPi) * -20.0f, 0, 1, 0);                                         // transformFirstPerson
            rlRotatef(std::sin(sw * kPi) * -20.0f, 0, 0, 1);
            rlRotatef(std::sin(sw * kPi) * -80.0f, 1, 0, 0);
            rlRotatef(-45.0f, 0, 1, 0);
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
    }
    EndMode3D();
    EndTextureMode();
    DrawTextureRec(handRT_.texture, {0, 0, static_cast<float>(w), -static_cast<float>(h)}, {0, 0}, WHITE);
}

}  // namespace mc::client
