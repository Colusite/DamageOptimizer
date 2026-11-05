// How much can be put on a piece.
#pragma once

#include "setup.hpp"

constexpr int FULL_POTATO_BOOKS = 15;
constexpr int HOT_POTATO_BOOKS  = 10;
constexpr int FULL_STARS        = 5;
constexpr int FULL_MASTER_STARS = 5;

struct Worn { Slot slot; Piece piece; };
