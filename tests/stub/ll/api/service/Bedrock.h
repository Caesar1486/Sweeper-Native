#pragma once
#include "mc/world/level/Level.h"
namespace ll::service { Level*& currentLevel(); inline Level* getLevel() { return currentLevel(); } }
