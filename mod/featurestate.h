#pragma once
// A feature's state owned by the runtime but declared in the feature's own runtime_<feature>.h, which only the runtime
// parts that use it include: runtime.h names the type without defining it (`struct EngageState;
// mod::FeatureState<EngageState> eng;`), so a change to the state recompiles those parts, not every runtime part.
//
// The state is made on first use (default-constructed, as a member would be) by a part that sees its definition, and
// that part also gives the deleter, so the Runtime's own constructor and destructor never need the type. Game thread
// (or the runtime lock), like the members it replaces. Not copyable.
namespace mod {

template<class T> class FeatureState {
public:
    FeatureState() = default;
    FeatureState(const FeatureState&) = delete;
    FeatureState& operator=(const FeatureState&) = delete;
    ~FeatureState() {
#ifndef MUTANT_FEATURESTATE_KEPT
        if (p_) drop_(p_);
#endif
    }
    T& operator*() const {
#ifndef MUTANT_FEATURESTATE_EVERY_USE
        if (!p_)
#endif
        { if (p_) drop_(p_); p_ = new T(); drop_ = [](T* x) { delete x; }; }
        return *p_;
    }
    T* operator->() const { return &**this; }
private:
    mutable T* p_ = nullptr;
    mutable void (*drop_)(T*) = nullptr;
};

}  // namespace mod
