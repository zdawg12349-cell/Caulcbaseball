RETRO DIAMOND 9 - textures

This folder is intentionally empty of image files. Every texture in the game is
generated in code when the program starts, so the calculator build loads no
image data:

  crowd A, crowd B  32x32 RGB565  make_crowd() in src/entities/stadium.cpp
                                  (seats plus randomly dressed spectators)
  scoreboard        128x32 RGB565 drawn from the live score by
                                  src/interface/scoreboard.cpp

Textures are only sampled on the HIGH graphics setting. LOW and MEDIUM fill the
same polygons with each texture's average color.

See ASSETS.md for the other asset formats.
