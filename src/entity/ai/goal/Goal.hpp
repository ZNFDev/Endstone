// net.minecraft.entity.ai.goal.Goal / PrioritizedGoal / GoalSelector
#pragma once

#include <algorithm>
#include <bitset>
#include <memory>
#include <vector>

namespace mc::entity::ai {

class Goal {
public:
    enum class Flag { Move, Look, Jump, Target };
    using Flags = std::bitset<4>;
    static constexpr Flags flags(std::initializer_list<Flag> l) {
        unsigned long v = 0;
        for (Flag f : l) v |= 1ul << static_cast<int>(f);
        return Flags(v);
    }
    virtual ~Goal() = default;
    virtual bool shouldExecute() = 0;
    virtual bool shouldContinueExecuting() { return shouldExecute(); }
    virtual bool isPreemptible() const { return true; }
    virtual void startExecuting() {}
    virtual void resetTask() {}
    virtual void tick() {}
    virtual void setMutexFlags(const Flags& f) { flags_ = f; }
    virtual Flags getMutexFlags() const { return flags_; }

private:
    Flags flags_;
};

class PrioritizedGoal : public Goal {
public:
    PrioritizedGoal(int priority, std::unique_ptr<Goal> inner) : owned_(std::move(inner)), inner_(owned_.get()), priority_(priority) {}
    PrioritizedGoal(int priority, Goal* borrowed) : inner_(borrowed), priority_(priority) {}
    bool isPreemptedBy(const PrioritizedGoal& o) const { return isPreemptible() && o.priority_ < priority_; }
    bool shouldExecute() override { return inner_->shouldExecute(); }
    bool shouldContinueExecuting() override { return inner_->shouldContinueExecuting(); }
    bool isPreemptible() const override { return inner_->isPreemptible(); }
    void startExecuting() override { if (!running_) { running_ = true; inner_->startExecuting(); } }
    void resetTask() override { if (running_) { running_ = false; inner_->resetTask(); } }
    void tick() override { inner_->tick(); }
    void setMutexFlags(const Flags& f) override { inner_->setMutexFlags(f); }
    Flags getMutexFlags() const override { return inner_->getMutexFlags(); }
    bool isRunning() const { return running_; }
    int getPriority() const { return priority_; }
    Goal* getGoal() const { return inner_; }

private:
    std::unique_ptr<Goal> owned_;
    Goal* inner_;
    int priority_;
    bool running_ = false;
};

class GoalSelector {
public:
    Goal* addGoal(int priority, std::unique_ptr<Goal> g) {
        Goal* raw = g.get();
        goals_.push_back(std::make_unique<PrioritizedGoal>(priority, std::move(g)));
        return raw;
    }
    // adds a goal owned by someone else (vanilla's fields that are removed and re-added, like the skeleton's combat goals)
    Goal* addGoalRef(int priority, Goal* g) {
        goals_.push_back(std::make_unique<PrioritizedGoal>(priority, g));
        return g;
    }
    void removeGoal(Goal* g) {
        for (auto& p : goals_) if (p->getGoal() == g && p->isRunning()) p->resetTask();
        for (auto& slot : flagGoals_) if (slot && slot->getGoal() == g) slot = nullptr;
        goals_.erase(std::remove_if(goals_.begin(), goals_.end(), [&](const auto& p) { return p->getGoal() == g; }), goals_.end());
    }
    void tick() {
        // goalCleanup: stop goals that ended, were disabled, or no longer want to run
        for (auto& p : goals_)
            if (p->isRunning() && ((p->getMutexFlags() & disabled_).any() || !p->shouldContinueExecuting())) p->resetTask();
        for (auto& slot : flagGoals_) if (slot && !slot->isRunning()) slot = nullptr;
        // goalUpdate: start goals whose flags are free or held by a lower-priority goal
        for (auto& p : goals_) {
            if (p->isRunning() || (p->getMutexFlags() & disabled_).any()) continue;
            const Goal::Flags f = p->getMutexFlags();
            bool ok = true;
            for (int i = 0; i < 4 && ok; ++i)
                if (f[i] && flagGoals_[i] && !flagGoals_[i]->isPreemptedBy(*p)) ok = false;
            if (!ok || !p->shouldExecute()) continue;
            for (int i = 0; i < 4; ++i)
                if (f[i]) {
                    if (flagGoals_[i]) flagGoals_[i]->resetTask();
                    flagGoals_[i] = p.get();
                }
            p->startExecuting();
        }
        // goalTick
        for (auto& p : goals_) if (p->isRunning()) p->tick();
    }
    std::vector<const PrioritizedGoal*> getRunningGoals() const {
        std::vector<const PrioritizedGoal*> out;
        for (const auto& p : goals_) if (p->isRunning()) out.push_back(p.get());
        return out;
    }
    void disableFlag(Goal::Flag f) { disabled_.set(static_cast<size_t>(f)); }
    void enableFlag(Goal::Flag f) { disabled_.reset(static_cast<size_t>(f)); }
    void setFlag(Goal::Flag f, bool enabled) { if (enabled) enableFlag(f); else disableFlag(f); }
    size_t size() const { return goals_.size(); }

private:
    std::vector<std::unique_ptr<PrioritizedGoal>> goals_;  // insertion order, as vanilla's LinkedHashSet
    PrioritizedGoal* flagGoals_[4] = {};
    Goal::Flags disabled_;
};

}  // namespace mc::entity::ai
