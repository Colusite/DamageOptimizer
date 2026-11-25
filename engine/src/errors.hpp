// What can go wrong with a question from the page. The page has a sentence for each code.
#pragma once

#include <stdexcept>

struct JobError : std::runtime_error { using std::runtime_error::runtime_error; }; // the text is the code

constexpr const char* BAD_REQUEST      = "BAD_REQUEST";
constexpr const char* NO_PRICES        = "NO_PRICES";
constexpr const char* NO_PROFILE       = "NO_PROFILE";
constexpr const char* INVENTORY_HIDDEN = "INVENTORY_HIDDEN";
constexpr const char* NO_WEAPON        = "NO_WEAPON";
