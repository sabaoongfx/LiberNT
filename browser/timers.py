# Run inside dll/win32/lntweb of a scratch checkout: adds the LAP timers to view.cpp, script.cpp and lntwebp.h
import re
def ed(f,rs):
    s=open(f).read()
    for a,b in rs:
        assert s.count(a)==1,(f,a,s.count(a)); s=s.replace(a,b)
    open(f,'w').write(s)
s=open('lntwebp.h').read(); i=s.rindex('#pragma once')+len('#pragma once')
inc=s.index('struct ScriptValue')
s=s[:inc]+'''extern "C" ULONG __cdecl DbgPrintEx(ULONG, ULONG, PCSTR, ...);
struct Lap
{
    const char *Name; LARGE_INTEGER Start; static inline thread_local int Depth;
    char Text[48]; Lap(const char *What, unsigned Number) : Name(Text) { wsprintfA(Text, "%s-%x", What, Number); Depth++; QueryPerformanceCounter(&Start); }
    Lap(const char *What) : Name(What) { Depth++; QueryPerformanceCounter(&Start); }
    ~Lap() { LARGE_INTEGER End, Rate; QueryPerformanceCounter(&End); QueryPerformanceFrequency(&Rate); Depth--;
             int Ms = (int)((End.QuadPart - Start.QuadPart) * 1000 / Rate.QuadPart);
             if (Ms >= 15) DbgPrintEx(101, 0, "LAP %lu %lu %d %s %d\\n", GetTickCount(), GetCurrentThreadId(), Depth, Name, Ms); }
};

'''+s[inc:]; open('lntwebp.h','w').write(s)
ed('view.cpp',[('        Result->Owner->LoadInlineFontFaces(Html);\n','        { Lap L("fonts"); Result->Owner->LoadInlineFontFaces(Html); }\n        Lap L2("build");\n'),
('        Result.Document->media_changed();\n        Result.Document->render((litehtml::pixel_t)std::max(Width, 1));\n        Places.Restore(Result.Document);\n','        Lap L0("measure-all");\n        { Lap L("measure-media"); Result.Document->media_changed(); }\n        { Lap L("measure-render"); Result.Document->render((litehtml::pixel_t)std::max(Width, 1)); }\n        Places.Restore(Result.Document);\n        Lap L3("measure-record");\n'),
('    Self->Document->media_changed();\n    Self->Document->render((litehtml::pixel_t)std::max(Width, 1));\n    Self->Document->allow_selection(false);\n    Self->Places.Restore(Self->Document);\n','    Lap L0("ui-layout-all");\n    { Lap L("ui-media"); Self->Document->media_changed(); }\n    { Lap L("ui-render"); Self->Document->render((litehtml::pixel_t)std::max(Width, 1)); }\n    Self->Document->allow_selection(false);\n    Self->Places.Restore(Self->Document);\n    Lap L3("ui-place");\n'),
('    Old.clear();\n    OldDocument.reset();\n    OldOwner.reset();\n','    { Lap L("adopt-oldfields"); Old.clear(); }\n    { Lap L("adopt-olddoc"); OldDocument.reset(); }\n    { Lap L("adopt-oldowner"); OldOwner.reset(); }\n'),
('ViewProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)\n{\n','ViewProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)\n{\n    Lap LapMessage("msg", Message);\n'),
('FieldProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR Data)\n{\n','FieldProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR Data)\n{\n    Lap LapMessage("field", Message);\n'),
('                Self->Document->draw((litehtml::uint_ptr)&Context, 0, (litehtml::pixel_t)-Self->ScrollY, &Clip);\n','                { Lap L("ui-paint"); Self->Document->draw((litehtml::uint_ptr)&Context, 0, (litehtml::pixel_t)-Self->ScrollY, &Clip); }\n')])
s=open('script.cpp').read(); m=re.search(r'\nScript::CallGlobal\((const char \*(\w+))[^)]*\)\s*\{\n',s); assert m
s=s[:m.end()]+'    Lap LapCall(%s);\n'%m.group(2)+s[m.end():]; open('script.cpp','w').write(s)
