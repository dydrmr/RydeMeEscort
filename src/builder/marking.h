// The districts builder's keys and state: which district is being marked, the text boxes, and saving after each change.
// No game or hook code: the plugin hands it key presses and the player's place, and it asks for files through Files.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "districts.h"

namespace districts {

struct Files {
    // 1 read, 0 there is none, -1 it can't be read.
    std::function<int(std::string& text)> read;
    std::function<bool(const std::string& text)> write;
};

class Editor {
public:
    enum class Key { Toggle, Corner, Undo, New, Next, Text, Backspace, Enter, Cancel };
    enum class Box { None, Name, Type };

    explicit Editor(Files files) : files_(std::move(files)) {}
    // Reads the file. False with a message when it can't be used (nothing is written over it then).
    bool load();
    // A key press at the player's place HERE (at their feet). TEXT: what a Text key types.
    void press(Key key, const Point& here, const std::string& text = "");

    bool on() const { return on_; }
    Box box() const { return box_; }
    const std::string& typed() const { return typed_; }
    const std::vector<District>& all() const { return list_; }
    int version() const { return changes_; }  // goes up when the list or the picked district changes
    int selected() const { return selected_; }  // -1: none
    // The next message for the player, "" when there is none.
    std::string takeMessage();

private:
    void say(const std::string& text) { message_ = text; }
    void enter(const Point& here);
    // Reads the file again (keeping hand edits), applies CHANGE to the selected district and writes it.
    bool change(const std::function<void(District&)>& edit);
    bool save(const std::vector<District>& next);

    Files files_;
    std::vector<District> list_;
    int selected_ = -1, changes_ = 0;
    bool on_ = false;
    Box box_ = Box::None;
    std::string typed_, message_;
    District draft_;
};

}  // namespace districts
