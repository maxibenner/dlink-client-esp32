#pragma once
#include <stdint.h>

/* Adafruit GFX classic 5x7 font, printable ASCII subset.
Software License Agreement (BSD License)

Copyright (c) 2012 Adafruit Industries.  All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

- Redistributions of source code must retain the above copyright notice,
  this list of conditions and the following disclaimer.
- Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
*/

namespace oled {
// Proportional columns from the approved DLink v6 preview, low bit first.
// Printable ASCII, followed by ä, ö, ü and the ellipsis. Zero-padded on the right.
constexpr uint8_t glyphs[][5] = {
    {0, 0, 0}, // space
    {95}, // !
    {7, 0, 7}, // "
    {20, 127, 20, 127, 20}, // #
    {36, 42, 127, 42, 18}, // $
    {35, 19, 8, 100, 98}, // %
    {54, 73, 86, 32, 80}, // &
    {8, 7, 3}, // '
    {28, 34, 65}, // (
    {65, 34, 28}, // )
    {42, 28, 127, 28, 42}, // *
    {8, 8, 62, 8, 8}, // +
    {128, 112, 48}, // ,
    {8, 8, 8, 8, 8}, // -
    {96, 96}, // .
    {32, 16, 8, 4, 2}, // /
    {62, 65, 65, 65, 62}, // 0
    {66, 127, 64}, // 1
    {114, 73, 73, 73, 70}, // 2
    {33, 65, 73, 77, 51}, // 3
    {24, 20, 18, 127, 16}, // 4
    {39, 69, 69, 69, 57}, // 5
    {60, 74, 73, 73, 49}, // 6
    {65, 33, 17, 9, 7}, // 7
    {54, 73, 73, 73, 54}, // 8
    {70, 73, 73, 41, 30}, // 9
    {20}, // :
    {64, 52}, // ;
    {8, 20, 34, 65}, // <
    {20, 20, 20, 20, 20}, // =
    {65, 34, 20, 8}, // >
    {2, 1, 89, 9, 6}, // ?
    {62, 65, 93, 89, 78}, // @
    {124, 18, 17, 18, 124}, // A
    {127, 73, 73, 73, 54}, // B
    {62, 65, 65, 65, 34}, // C
    {127, 65, 65, 65, 62}, // D
    {127, 73, 73, 73, 65}, // E
    {127, 9, 9, 9, 1}, // F
    {62, 65, 65, 81, 115}, // G
    {127, 8, 8, 8, 127}, // H
    {65, 127, 65}, // I
    {32, 64, 65, 63, 1}, // J
    {127, 8, 20, 34, 65}, // K
    {127, 64, 64, 64, 64}, // L
    {127, 2, 28, 2, 127}, // M
    {127, 4, 8, 16, 127}, // N
    {62, 65, 65, 65, 62}, // O
    {127, 9, 9, 9, 6}, // P
    {62, 65, 81, 33, 94}, // Q
    {127, 9, 25, 41, 70}, // R
    {38, 73, 73, 73, 50}, // S
    {3, 1, 127, 1, 3}, // T
    {63, 64, 64, 64, 63}, // U
    {31, 32, 64, 32, 31}, // V
    {63, 64, 56, 64, 63}, // W
    {99, 20, 8, 20, 99}, // X
    {3, 4, 120, 4, 3}, // Y
    {97, 89, 73, 77, 67}, // Z
    {127, 65, 65, 65}, // [
    {2, 4, 8, 16, 32}, // backslash
    {65, 65, 65, 127}, // ]
    {4, 2, 1, 2, 4}, // ^
    {64, 64, 64, 64, 64}, // _
    {3, 7, 8}, // `
    {32, 84, 84, 84, 120}, // a
    {127, 40, 68, 68, 56}, // b
    {56, 68, 68, 68, 40}, // c
    {56, 68, 68, 40, 127}, // d
    {56, 84, 84, 84, 24}, // e
    {4, 126, 5, 1}, // f
    {24, 164, 164, 156, 120}, // g
    {127, 8, 4, 4, 120}, // h
    {68, 125, 64}, // i
    {32, 64, 68, 61}, // j
    {127, 16, 40, 68}, // k
    {65, 127, 64}, // l
    {124, 4, 120, 4, 120}, // m
    {124, 8, 4, 4, 120}, // n
    {56, 68, 68, 68, 56}, // o
    {252, 24, 36, 36, 24}, // p
    {24, 36, 36, 24, 252}, // q
    {124, 8, 4, 4, 8}, // r
    {72, 84, 84, 84, 36}, // s
    {4, 63, 68, 64}, // t
    {60, 64, 64, 32, 124}, // u
    {28, 32, 64, 32, 28}, // v
    {60, 64, 48, 64, 60}, // w
    {68, 40, 16, 40, 68}, // x
    {76, 144, 144, 144, 124}, // y
    {68, 100, 84, 76, 68}, // z
    {8, 54, 65}, // {
    {119}, // |
    {65, 54, 8}, // }
    {2, 1, 2, 4, 2}, // ~
    {32, 85, 84, 85, 120}, // ä
    {56, 69, 68, 69, 56}, // ö
    {60, 65, 64, 33, 124}, // ü
    {64, 0, 64, 0, 64}, // …
};
} // namespace oled
