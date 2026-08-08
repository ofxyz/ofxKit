#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace ofkitty {

// ============================================================================
// UndoStack
// ============================================================================
// Command-based undo/redo for ofKitty apps. Push undo + redo callables when
// an edit completes (e.g. on mouse release after a drag). Runtime wires
// edit.undo / edit.redo shortcuts and an Edit menu — see docs/undo.md.
//
//   runtime().undoStack().push("Move item",
//       [&]{ restore(before); },
//       [&]{ restore(after); });
//
// For copyable state, use pushSnapshot() (stores before/after copies).
// ============================================================================

struct UndoRecord {
    std::string           label;
    std::function<void()> undo;
    std::function<void()> redo;
};

class UndoStack {
public:
    void push(UndoRecord rec);
    void push(std::string label, std::function<void()> undo, std::function<void()> redo);

    template<typename T, typename Apply>
    void pushSnapshot(std::string label, T before, T after, Apply apply);

    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }

    void undo();
    void redo();
    void clear();

    const std::string& undoLabel() const { return m_undoLabel; }
    const std::string& redoLabel() const { return m_redoLabel; }

    void setLimit(std::size_t maxRecords);
    std::size_t limit() const { return m_limit; }

private:
    void trimUndo();
    void invalidateRedo();

    std::vector<UndoRecord> m_undo;
    std::vector<UndoRecord> m_redo;
    std::string             m_undoLabel;
    std::string             m_redoLabel;
    std::size_t             m_limit {100};
};

template<typename T, typename Apply>
void UndoStack::pushSnapshot(std::string label, T before, T after, Apply apply) {
    push(std::move(label),
         [before, apply] { apply(before); },
         [after, apply] { apply(after); });
}

} // namespace ofkitty
