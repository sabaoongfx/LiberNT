/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The way up of a photo
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace lntweb
{

/* Reads the Exif orientation of a JPEG file: 1 to 8, and 1 when the file does not tell */
/* TODO: the orientation in PNG and WebP files */
inline int
PhotoOrientation(const std::string &Data)
{
    const unsigned char *Bytes = (const unsigned char *)Data.data();
    size_t At = 2;

    if (Data.size() < 4 || Bytes[0] != 0xFF || Bytes[1] != 0xD8)
        return 1;
    while (Data.size() - At >= 4 && Bytes[At] == 0xFF)
    {
        unsigned char Kind = Bytes[At + 1];
        size_t Length = Bytes[At + 2] << 8 | Bytes[At + 3];

        if (Kind == 0xFF)
        {
            At++;
            continue;
        }
        if (Kind == 0xDA || Kind == 0xD9 || Length < 2 || Length > Data.size() - At - 2)
            return 1;
        if (Kind == 0xE1 && Length >= 16 && Data.compare(At + 4, 6, std::string("Exif\0\0", 6)) == 0)
        {
            const unsigned char *Tiff = Bytes + At + 10;
            size_t Size = Length - 8;
            bool Little = Tiff[0] == 'I';
            auto Short = [&](size_t Place) -> uint32_t {
                return Little ? Tiff[Place] | Tiff[Place + 1] << 8 : Tiff[Place] << 8 | Tiff[Place + 1];
            };
            auto Long = [&](size_t Place) -> uint32_t {
                return Little ? Short(Place) | Short(Place + 2) << 16 : Short(Place) << 16 | Short(Place + 2);
            };

            if (Tiff[0] != Tiff[1] || (Tiff[0] != 'I' && Tiff[0] != 'M') || Short(2) != 42)
                return 1;
            size_t Table = Long(4);
            if (Table > Size - 2)
                return 1;
            size_t Count = Short(Table);
            for (size_t Entry = Table + 2; Count && Size - Entry >= 12; Count--, Entry += 12)
            {
                if (Short(Entry) != 0x0112)
                    continue;
                uint32_t Value = Short(Entry + 8);
                return Short(Entry + 2) == 3 && Long(Entry + 4) == 1 && Value >= 1 && Value <= 8 ? (int)Value : 1;
            }
            return 1;
        }
        At += 2 + Length;
    }
    return 1;
}

inline bool
SwapsSides(int Orientation)
{
    return Orientation >= 5;
}

/* Writes the picture the right way up. Strides are in pixels; the target has the sides of the source, swapped if SwapsSides(). */
inline void
TurnPhoto(const uint32_t *Source, size_t SourceStride, size_t Width, size_t Height, int Orientation, uint32_t *Target,
          size_t TargetStride)
{
    size_t Columns = SwapsSides(Orientation) ? Height : Width, Rows = SwapsSides(Orientation) ? Width : Height;
    bool FromRight = Orientation == 2 || Orientation == 3 || Orientation == 7 || Orientation == 8;
    bool FromBottom = Orientation == 3 || Orientation == 4 || Orientation == 6 || Orientation == 7;

    for (size_t Row = 0; Row < Rows; Row++)
    {
        for (size_t Column = 0; Column < Columns; Column++)
        {
            size_t X = SwapsSides(Orientation) ? Row : Column, Y = SwapsSides(Orientation) ? Column : Row;

            X = FromRight ? Width - 1 - X : X;
            Y = FromBottom ? Height - 1 - Y : Y;
            Target[Row * TargetStride + Column] = Source[Y * SourceStride + X];
        }
    }
}

}
