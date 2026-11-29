// net.minecraft.entity.passive.fish.TropicalFishEntity (logic only: the variant int packs shape, pattern and two colours; no renderer yet)
#pragma once

#include "entity/passive/fish/AbstractGroupFishEntity.hpp"

namespace mc::entity {

class TropicalFishEntity : public AbstractGroupFishEntity {
public:
    TropicalFishEntity(const EntityType& t, World* w) : AbstractGroupFishEntity(t, w) {}
    static const EntityType& tropicalType() {
        static EntityType t = [] { EntityType e; e.name = "tropical_fish"; e.classification = EntityClassification::WaterCreature; e.size = EntitySize::flexible(0.5f, 0.4f); return e; }();
        return t;
    }
    explicit TropicalFishEntity(World* w) : TropicalFishEntity(tropicalType(), w) {}
    int getMaxGroupSize() const override { return 9; }
    int variant = 0;
    static int shape(int v) { return v & 255; }
    static int pattern(int v) { return (v & 65535) >> 8; }
    static int bodyColor(int v) { return (v & 16711680) >> 16; }
    static int patternColor(int v) { return (v & -16777216) >> 24; }
    void init() override {
        AbstractGroupFishEntity::init();
        static const int kSpecial[] = {65536, 459264, 7679, 117506305, 117899265, 185008129, 117441793, 118161664, 65537, 67108865, 917504, 918016, 16778497, 66816,
                                       263168, 262144, 67371009, 328976, 458752, 459008, 16777473, 67305475, 67174657, 1181184};
        if (rand_.nextFloat() < 0.9f) variant = kSpecial[rand_.nextInt(int(sizeof(kSpecial) / sizeof(int)))];
        else {
            const int i = rand_.nextInt(2), j = rand_.nextInt(6), k = rand_.nextInt(15), l = rand_.nextInt(15);
            variant = i | (j << 8) | (k << 16) | (l << 24);
        }
    }
};

}  // namespace mc::entity
