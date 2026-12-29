#include "marking.h"

#include <cmath>

#include "surge.h"

namespace districts {
namespace {

constexpr std::size_t kMaxText = 40;
constexpr float kSameCorner = 2;  // metres: closer to the last corner than this is the same press twice
const char* const kFileName = "RydeMeEscortDistricts.json";

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(' ');
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(' ') - a + 1);
}

}  // namespace

std::string Editor::takeMessage() {
    std::string out;
    out.swap(message_);
    return out;
}

bool Editor::load() {
    std::string text, why;
    const int result = files_.read(text);
    changes_++;
    if (result == 0) {
        list_.clear();
        selected_ = -1;
        return true;
    }
    std::vector<District> next;
    if (result < 0) why = "it can't be opened";
    if (result < 0 || !parse(text, next, why)) {
        say(std::string(kFileName) + " could not be used: " + why + ". Nothing was changed.");
        return false;
    }
    // The selected district again, wherever a hand edit moved it to.
    const std::string name = selected_ >= 0 ? list_[static_cast<std::size_t>(selected_)].name : "";
    list_ = next;
    selected_ = -1;
    for (std::size_t i = 0; i < list_.size(); i++)
        if (!name.empty() && list_[i].name == name) selected_ = static_cast<int>(i);
    return true;
}

bool Editor::save(const std::vector<District>& next) {
    if (!files_.write(dump(next))) {
        say(std::string(kFileName) + " can't be written (is it open in another program?). Nothing was changed.");
        return false;
    }
    list_ = next;
    changes_++;
    return true;
}

bool Editor::change(const std::function<void(District&)>& edit) {
    if (!load()) return false;
    if (selected_ < 0) {
        say("That district is no longer in the file. Press N to start one, or U to pick another.");
        return false;
    }
    std::vector<District> next = list_;
    edit(next[static_cast<std::size_t>(selected_)]);
    return save(next);
}

void Editor::enter(const Point&) {
    if (box_ == Box::Name) {
        draft_ = District{};
        draft_.name = trim(typed_);
        if (draft_.name.empty()) return;
        for (const District& d : list_)
            if (d.name == draft_.name) return say("There is already a district called " + d.name + ".");
        box_ = Box::Type;
        typed_.clear();
        return;
    }
    const std::string type = trim(typed_);
    surge::Profile profile;
    if (!type.empty() && !surge::profileFrom(type, profile))
        return say("No such type. Try Suburban, Residential, Business, Nightlife beach, Village or Rural, or leave it empty.");
    draft_.type = type.empty() ? "" : surge::profileName(profile);
    if (!load()) return;  // the box stays open: fix the file, press Enter again
    std::vector<District> next = list_;
    next.push_back(draft_);
    if (!save(next)) return;
    selected_ = static_cast<int>(list_.size()) - 1;
    changes_++;
    box_ = Box::None;
    typed_.clear();
    say(draft_.name + ": go to its first corner and press K.");
}

void Editor::press(Key key, const Point& here, const std::string& text) {
    if (box_ != Box::None) {
        if (key == Key::Text && typed_.size() + text.size() <= kMaxText) typed_ += text;
        if (key == Key::Backspace)
            while (!typed_.empty()) {
                const unsigned char c = static_cast<unsigned char>(typed_.back());
                typed_.pop_back();
                if ((c & 0xC0) != 0x80) break;  // stop at the first byte of a UTF-8 character
            }
        if (key == Key::Enter) enter(here);
        if (key == Key::Cancel) {
            box_ = Box::None;
            typed_.clear();
            say("No district added");
        }
        return;
    }
    if (key == Key::Toggle) {
        on_ = !on_;
        if (on_) load();
        return;
    }
    if (!on_) return;
    if (key == Key::New) {
        if (!load()) return;
        box_ = Box::Name;
        typed_.clear();
        return;
    }
    if (key == Key::Next) {
        if (!load()) return;
        if (list_.empty()) return say("No districts yet. Press N to start one.");
        selected_ = (selected_ + 1) % static_cast<int>(list_.size());
        return;
    }
    if (key != Key::Corner && key != Key::Undo) return;
    if (selected_ < 0) return say("Press N to start a district, or U to pick one.");
    const std::vector<Point>& corners = list_[static_cast<std::size_t>(selected_)].corners;
    if (key == Key::Corner) {
        if (!corners.empty() && std::hypot(corners.back().x - here.x, corners.back().y - here.y) < kSameCorner)
            return say("The last corner is already here");
        change([&](District& d) { d.corners.push_back(here); });
    } else {
        if (corners.empty()) return say("No corner to remove");
        change([](District& d) {
            if (!d.corners.empty()) d.corners.pop_back();
        });
    }
}

}  // namespace districts
