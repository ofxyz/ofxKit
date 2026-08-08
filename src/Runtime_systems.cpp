// Runtime_systems.cpp — system lifecycle registry (update / named draw phases).

#include "Runtime.h"

#include "ofLog.h"

#include <algorithm>

namespace ofkitty {

void Runtime::ensureSystemsSorted()
{
    if (!m_systemsDirty)
        return;

    std::stable_sort(m_systems.begin(), m_systems.end(),
                     [](const SystemEntry& a, const SystemEntry& b) {
                         if (a.opts.priority != b.opts.priority)
                             return a.opts.priority < b.opts.priority;
                         return a.seq < b.seq;
                     });
    m_systemsDirty = false;
}

void Runtime::registerSystemEntry(SystemEntry entry)
{
    if (!entry.ptr) {
        ofLogWarning("ofxKit") << "registerSystem: null system pointer";
        return;
    }

    for (const auto& existing : m_systems) {
        if (existing.ptr == entry.ptr) {
            ofLogWarning("ofxKit")
                << "registerSystem: system '" << entry.ptr->getName()
                << "' is already registered";
            return;
        }
    }

    entry.seq = m_systemSeq++;
    if (m_attached && !entry.setupDone) {
        entry.ptr->setup(registry());
        entry.setupDone = true;
    }

    m_systems.push_back(std::move(entry));
    m_systemsDirty = true;
}

void Runtime::registerSystem(ecs::ISystem& system, SystemOptions opts)
{
    SystemEntry entry;
    entry.ptr  = &system;
    entry.opts = std::move(opts);
    registerSystemEntry(std::move(entry));
}

void Runtime::unregisterSystem(ecs::ISystem& system)
{
    auto it = std::find_if(m_systems.begin(), m_systems.end(),
                           [&](const SystemEntry& e) { return e.ptr == &system; });
    if (it == m_systems.end())
        return;

    if (it->setupDone && it->ptr)
        it->ptr->cleanup(registry());

    m_systems.erase(it);
    m_systemsDirty = true;
}

void Runtime::updateSystems(float deltaTime)
{
    ensureSystemsSorted();
    auto& reg = registry();
    for (auto& entry : m_systems) {
        if (!entry.opts.update || !entry.ptr || !entry.ptr->isEnabled())
            continue;
        entry.ptr->update(reg, deltaTime);
    }
}

void Runtime::drawSystems(const std::string& phase)
{
    if (phase.empty())
        return;

    ensureSystemsSorted();
    auto& reg = registry();
    for (auto& entry : m_systems) {
        if (entry.opts.drawPhase != phase || !entry.ptr || !entry.ptr->isEnabled())
            continue;
        entry.ptr->draw(reg);
    }
}

void Runtime::cleanupSystems()
{
    // Destroy in reverse registration order so dependents unwind first.
    for (auto it = m_systems.rbegin(); it != m_systems.rend(); ++it) {
        if (it->setupDone && it->ptr)
            it->ptr->cleanup(registry());
        it->setupDone = false;
    }
    m_systems.clear();
    m_systemsDirty = false;
}

} // namespace ofkitty
