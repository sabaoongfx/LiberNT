/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     BCM43224 enumeration ROM and SPROM parsing
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "chip.c"

int Checks, Failures;

#define CIA(mfg, id)                ((ULONG)(mfg) << 20 | (id) << 8 | 1)
#define CIB(rev, nsw, nmw, nsp, nmp) ((ULONG)(rev) << 24 | (nsw) << 19 | (nmw) << 14 | (nsp) << 9 | (nmp) << 4 | 1)
#define MP                          0x00000003
#define ASD(addr, port, type)       ((ULONG)(addr) | (port) << 8 | (type) | 5)
#define SLAVE                       0x00
#define BRIDGE                      0x40
#define SWRAP                       0x80
#define MWRAP                       0xC0
#define END                         0x0000000F

typedef struct _ROM
{
    const ULONG *Words;
    ULONG Count;
    ULONG Reads;
} ROM;

static ULONG
ReadRom(PVOID Context, ULONG Index)
{
    ROM *Rom = Context;

    CHECK(Index < BCM_EROM_WORDS);
    Rom->Reads++;
    return Index < Rom->Count ? Rom->Words[Index] : 0;
}

static BOOLEAN
Parse(const ULONG *Words, ULONG Count, BCM_CORE *Cores, ULONG *CoreCount)
{
    ROM Rom = { Words, Count, 0 };
    BOOLEAN Result = BcmParseErom(ReadRom, &Rom, Cores, CoreCount);

    CHECK(Rom.Reads <= 2 * BCM_EROM_WORDS);
    if (!Result)
        CHECK(*CoreCount == 0);
    return Result;
}

#define PARSE(w) Parse(w, sizeof(w) / sizeof((w)[0]), Cores, &Count)

static void
TestErom(void)
{
    static const ULONG Good[] =
    {
        CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 1), MP, ASD(0x18000000, 0, SLAVE), ASD(0x18100000, 0, MWRAP),
        0,
        CIA(0x4BF, 0x812), CIB(23, 0, 1, 1, 1), MP, ASD(0x18001000, 0, SLAVE), ASD(0x18101000, 0, MWRAP),
        CIA(0x4BF, 0x820), CIB(16, 0, 1, 2, 2), MP, MP, ASD(0x18002000, 0, SLAVE),
        ASD(0x08000000, 1, SLAVE) | 0x30, 0x08000000, ASD(0x80000000, 1, SLAVE) | 0x38, 1, 0x80000008, 0,
        ASD(0x18102000, 0, MWRAP),
        CIA(0x43B, 0x301), CIB(1, 1, 0, 1, 0), ASD(0x18003000, 0, SLAVE), ASD(0x18103000, 0, SWRAP),
        CIA(0x4BF, 0x135), CIB(0, 1, 0, 1, 0), ASD(0x18004000, 0, BRIDGE), ASD(0x18104000, 0, SWRAP),
        CIA(0x4BF, 0x367), CIB(0, 0, 0, 1, 0), ASD(0x18005000, 0, SLAVE),
        CIA(0x43B, 0xFFF), CIB(0, 1, 0, 1, 0), ASD(0x18006000, 0, SLAVE),
        END,
        CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 1),
    };
    static const ULONG NoEnd[] = { CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 0), ASD(0x18000000, 0, SLAVE), ASD(0x18100000, 0, MWRAP) };
    static const ULONG NoCib[] = { CIA(0x4BF, 0x800), MP, END };
    static const ULONG NoMasterPort[] = { CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 1), ASD(0x18000000, 0, SLAVE), ASD(0x18100000, 0, MWRAP), END };
    static const ULONG NoSlave[] = { CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 0), ASD(0x18100000, 0, MWRAP), END };
    static const ULONG NoWrapper[] = { CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 0), ASD(0x18000000, 0, SLAVE), END };
    static const ULONG BigWrapper[] = { CIA(0x4BF, 0x800), CIB(34, 0, 1, 1, 0), ASD(0x18000000, 0, SLAVE), ASD(0x18100000, 0, MWRAP) | 0x10, END };
    static const ULONG Empty[] = { END };
    ULONG Many[(BCM_MAX_CORES + 1) * 4 + 1], Removed[BCM_EROM_WORDS], Count, Index;
    BCM_CORE Cores[BCM_MAX_CORES];

    CHECK(PARSE(Good));
    CHECK(Count == 4);
    CHECK(Cores[0].Id == BCM_CORE_CHIPCOMMON && Cores[0].Manufacturer == 0x4BF && Cores[0].Revision == 34);
    CHECK(Cores[0].Base == 0x18000000 && Cores[0].Wrapper == 0x18100000);
    CHECK(Cores[1].Id == BCM_CORE_D11 && Cores[1].Revision == 23);
    CHECK(Cores[1].Base == 0x18001000 && Cores[1].Wrapper == 0x18101000);
    CHECK(Cores[2].Id == BCM_CORE_PCIE && Cores[2].Base == 0x18002000 && Cores[2].Wrapper == 0x18102000);
    CHECK(Cores[3].Id == 0x301 && Cores[3].Base == 0x18003000 && Cores[3].Wrapper == 0x18103000);

    CHECK(!PARSE(NoEnd));
    CHECK(!PARSE(NoCib));
    CHECK(!PARSE(NoMasterPort));
    CHECK(!PARSE(NoSlave));
    CHECK(!PARSE(NoWrapper));
    CHECK(!PARSE(BigWrapper));
    CHECK(!PARSE(Empty));

    memset(Removed, 0xFF, sizeof(Removed));
    CHECK(!PARSE(Removed));
    memset(Removed, 0, sizeof(Removed));
    CHECK(!PARSE(Removed));

    for (Index = 0; Index <= BCM_MAX_CORES; Index++)
    {
        Many[Index * 4] = CIA(0x4BF, 0x800 + Index);
        Many[Index * 4 + 1] = CIB(1, 0, 1, 1, 0);
        Many[Index * 4 + 2] = ASD(0x18000000 + Index * 0x1000, 0, SLAVE);
        Many[Index * 4 + 3] = ASD(0x18100000 + Index * 0x1000, 0, MWRAP);
    }
    Many[Index * 4] = END;
    CHECK(!PARSE(Many));
    Many[BCM_MAX_CORES * 4] = END;
    CHECK(PARSE(Many));
    CHECK(Count == BCM_MAX_CORES);
}

static UCHAR
ReferenceCrc(const UCHAR *Data, size_t Length)
{
    UCHAR Table[256] = { 0 }, Step = 1, Crc = 0xFF;
    int i, j;

    for (i = 128; i; i >>= 1)
    {
        Step = (Step >> 1) ^ ((Step & 1) ? 0xAB : 0);
        for (j = 0; j < 256; j += 2 * i)
            Table[i + j] = Table[j] ^ Step;
    }
    CHECK(Table[0xFF] == 0x9F);

    while (Length--)
        Crc = Table[Crc ^ *Data++];
    return Crc;
}

static void
Seal(USHORT *Words)
{
    UCHAR Bytes[BCM_SPROM_WORDS * 2];
    ULONG Index;

    for (Index = 0; Index < BCM_SPROM_WORDS; Index++)
    {
        Bytes[Index * 2] = (UCHAR)Words[Index];
        Bytes[Index * 2 + 1] = (UCHAR)(Words[Index] >> 8);
    }
    Words[219] = (USHORT)(Bytes[438] | (UCHAR)~ReferenceCrc(Bytes, 439) << 8);
}

static void
TestSprom(void)
{
    static const UCHAR Address[] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
    USHORT Words[BCM_SPROM_WORDS];
    BCM_SPROM Sprom;
    ULONG Index;

    for (Index = 0; Index < BCM_SPROM_WORDS; Index++)
        Words[Index] = (USHORT)(Index * 0x1235);
    Words[70] = 0x0211;
    Words[71] = 0x2233;
    Words[72] = 0x4455;
    Words[219] = 8;
    Seal(Words);
    CHECK(BcmParseSprom(Words, &Sprom));
    CHECK(Sprom.Revision == 8);
    CHECK(!memcmp(Sprom.Address, Address, sizeof(Address)));

    for (Index = 0; Index < BCM_SPROM_WORDS * 16; Index++)
    {
        Words[Index / 16] ^= 1 << (Index % 16);
        CHECK(!BcmParseSprom(Words, &Sprom));
        Words[Index / 16] ^= 1 << (Index % 16);
    }

    Words[219] = 9;
    Seal(Words);
    CHECK(BcmParseSprom(Words, &Sprom) && Sprom.Revision == 9);
    Words[219] = 4;
    Seal(Words);
    CHECK(!BcmParseSprom(Words, &Sprom));

    Words[219] = 8;
    Words[70] = 0x0311;
    Seal(Words);
    CHECK(!BcmParseSprom(Words, &Sprom));
    Words[70] = Words[71] = Words[72] = 0;
    Seal(Words);
    CHECK(!BcmParseSprom(Words, &Sprom));

    Words[70] = 0x0211;
    Words[0] = 0xFFFF;
    Seal(Words);
    CHECK(!BcmParseSprom(Words, &Sprom));

    memset(Words, 0xFF, sizeof(Words));
    CHECK(!BcmParseSprom(Words, &Sprom));
    memset(Words, 0, sizeof(Words));
    CHECK(!BcmParseSprom(Words, &Sprom));
}

int
main(void)
{
    TestErom();
    TestSprom();
    printf("bcm43224.chip: %d checks, %d failures\n", Checks, Failures);
    return Failures != 0;
}
