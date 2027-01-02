/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Web view photo orientation host test
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include "phototurn.h"

#include <cstdio>

static int Failures;

#define CHECK(Condition) \
    do \
    { \
        if (!(Condition)) \
        { \
            printf("line %d: %s\n", __LINE__, #Condition); \
            Failures++; \
        } \
    } while (0)

static std::string
Number(uint32_t Value, int Bytes, bool Little)
{
    std::string Text;

    for (int Byte = 0; Byte < Bytes; Byte++)
        Text += (char)(Value >> 8 * (Little ? Byte : Bytes - 1 - Byte));
    return Text;
}

static std::string
Photo(int Orientation, bool Little, int Type = 3, uint32_t Table = 8)
{
    std::string Tiff = std::string(Little ? "II" : "MM") + Number(42, 2, Little) + Number(Table, 4, Little) + Number(2, 2, Little);

    Tiff += Number(0x010F, 2, Little) + Number(2, 2, Little) + Number(3, 4, Little) + std::string("ab\0\0", 4);
    Tiff += Number(0x0112, 2, Little) + Number(Type, 2, Little) + Number(1, 4, Little) + Number(Orientation, 2, Little) + Number(0, 2, Little);
    Tiff += Number(0, 4, Little);
    std::string Exif = std::string("Exif\0\0", 6) + Tiff;
    return std::string("\xFF\xD8\xFF\xE0", 4) + Number(4, 2, false) + "JF\xFF\xFF\xE1" + Number((uint32_t)Exif.size() + 2, 2, false) + Exif +
           std::string("\xFF\xDA\0\2", 4);
}

/* Reads from a block of exactly the right size, so that a sanitizer sees every byte read after its end */
static int
Read(const std::string &Data)
{
    return lntweb::PhotoOrientation(std::string(Data.data(), Data.size()));
}

int
main()
{
    /* "abc" over "def", the way each orientation shows it */
    static const char *const Shown[] = { "abc/def", "cba/fed", "fed/cba", "def/abc", "ad/be/cf", "da/eb/fc", "fc/eb/da", "cf/be/ad" };

    for (int Orientation = 1; Orientation <= 8; Orientation++)
    {
        static const uint32_t Source[] = { 'a', 'b', 'c', 0, 'd', 'e', 'f', 0 };
        uint32_t Target[16] = {};
        std::string Text;
        size_t Columns = lntweb::SwapsSides(Orientation) ? 2 : 3, Rows = lntweb::SwapsSides(Orientation) ? 3 : 2;

        CHECK(Read(Photo(Orientation, true)) == Orientation);
        CHECK(Read(Photo(Orientation, false)) == Orientation);
        lntweb::TurnPhoto(Source, 4, 3, 2, Orientation, Target, 5);
        for (size_t Row = 0; Row < Rows; Row++)
        {
            for (size_t Column = 0; Column < Columns; Column++)
                Text += (char)Target[Row * 5 + Column];
            CHECK(!Target[Row * 5 + Columns]);
            Text += Row + 1 < Rows ? "/" : "";
        }
        if (Text != Shown[Orientation - 1])
        {
            printf("orientation %d: %s\n", Orientation, Text.c_str());
            Failures++;
        }
    }

    CHECK(Read("") == 1);
    CHECK(Read("\x89PNG and more") == 1);
    CHECK(Read(Photo(0, true)) == 1);
    CHECK(Read(Photo(9, true)) == 1);
    CHECK(Read(Photo(6, true, 4)) == 1);
    for (uint32_t Table : { 30u, 41u, 42u, 43u, 0x7FFFFFFFu, 0xFFFFFFFFu })
        CHECK(Read(Photo(6, true, 3, Table)) == 1);
    std::string Whole = Photo(6, true);
    for (size_t Length = 0; Length < Whole.size() - 4; Length++)
        CHECK(Read(Whole.substr(0, Length)) == 1);

    printf("lntweb.photo: %d failures\n", Failures);
    return Failures ? 1 : 0;
}
