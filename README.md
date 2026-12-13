# Black & White Redux

*Black & White*-style Trainable Creature & Moral Alignment God-Game built in **C++20 + SDL2** targeting **Linux, Windows, and Xbox One Dev Mode (`.appx`)**.

## Core Loop
- **Trainable Titan Creature:** Choose Wolf, Lion, or Ape; teach it with **Pet (Reward)** vs. **Slap (Punish)** feedback.
- **Good vs. Evil Alignment:** Benevolent miracles shift your God Hand, Temple, and Creature gold/cyan; wrathful acts shift crimson/obsidian.
- **Belief & Influence Ring:** Expand your village's Influence Ring to convert neutral towns.
- **Conquest & Achievements (`SDL_GetPrefPath()`).**

## Build (Linux)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/black_and_white_redux
```
