#include "ofxUnitTests.h"
#include "UndoStack.h"
#include "ofMain.h"

using ofkitty::UndoStack;

class ofApp : public ofxUnitTestsApp {
    void run() override {
        UndoStack stack;

        ofxTest(!stack.canUndo(), "empty stack cannot undo");
        ofxTest(!stack.canRedo(), "empty stack cannot redo");

        int value = 0;
        stack.push("Set to 1", [&] { value = 0; }, [&] { value = 1; });
        ofxTest(stack.canUndo(), "can undo after push");
        ofxTest(!stack.canRedo(), "redo cleared on push");
        ofxTest(stack.undoLabel() == "Set to 1", "undo label set");

        stack.undo();
        ofxTest(value == 0, "undo restores previous value");
        ofxTest(stack.canRedo(), "can redo after undo");
        ofxTest(stack.redoLabel() == "Set to 1", "redo label set");

        stack.redo();
        ofxTest(value == 1, "redo reapplies change");

        stack.push("Set to 2", [&] { value = 1; }, [&] { value = 2; });
        ofxTest(!stack.canRedo(), "new push clears redo branch");

        stack.clear();
        ofxTest(!stack.canUndo() && !stack.canRedo(), "clear empties both stacks");

        stack.pushSnapshot("Inc", 5, 10, [&](int v) { value = v; });
        stack.undo();
        ofxTest(value == 5, "pushSnapshot undo applies before");
        stack.redo();
        ofxTest(value == 10, "pushSnapshot redo applies after");

        stack.setLimit(2);
        stack.push("A", [] {}, [] {});
        stack.push("B", [] {}, [] {});
        stack.push("C", [] {}, [] {});
        ofxTest(stack.undoLabel() == "C", "limit trims oldest — top is C");
    }
};

#include "app/ofAppNoWindow.h"
#include "app/ofAppRunner.h"

int main() {
    ofSetupOpenGL(1, 1, OF_WINDOW);
    auto app = std::make_shared<ofApp>();
    ofRunApp(app);
    return 0;
}
