/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Web view page layout host test
 * COPYRIGHT:   Copyright 2026 Sabaoon Ullah <165472223+sabaoongfx@users.noreply.github.com>
 */

#include "effects.h"
#include <litehtml.h>
#include "drawlist.h"
#include "pagelayout.h"
#include "pagestyle.h"
#include "scrollboxes.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <iterator>

static int Failures;

namespace litehtml
{
struct parsed_stylesheets;
class selector_matches;
}

class TestContainer : public litehtml::document_container
{
public:
    std::string Fills;
    std::vector<float> Opacities;
    std::string Masks;

    void push_mask(litehtml::uint_ptr, const std::vector<litehtml::mask_layer> &Layers) override
    {
        for (const auto &Layer : Layers)
            Masks += Layer.source.url + (Layer.repeat == litehtml::background_repeat_no_repeat ? " once;" : ";");
    }
    litehtml::uint_ptr create_font(const litehtml::font_description &, const litehtml::document *,
                                   litehtml::font_metrics *Metrics) override
    {
        Metrics->font_size = 16;
        Metrics->height = 20;
        Metrics->ascent = 15;
        Metrics->descent = 5;
        Metrics->x_height = 8;
        Metrics->ch_width = 10;
        Metrics->draw_spaces = false;
        return 1;
    }
    void delete_font(litehtml::uint_ptr) override {}
    litehtml::pixel_t text_width(const char *Text, litehtml::uint_ptr) override
    {
        return (litehtml::pixel_t)(10 * (int)strlen(Text));
    }
    void draw_text(litehtml::uint_ptr, const char *, const litehtml::draw_text_opt &) override {}
    litehtml::pixel_t pt_to_px(float Points) const override { return (litehtml::pixel_t)(Points * 96 / 72); }
    litehtml::pixel_t get_default_font_size() const override { return 16; }
    const char *get_default_font_name() const override { return "Test"; }
    void draw_list_marker(litehtml::uint_ptr, const litehtml::list_marker &, const litehtml::clipping *) override {}
    litehtml::uint_ptr load_image(const std::string &, const std::string &, bool) override { return 1; }
    void get_image_size(litehtml::uint_ptr, litehtml::size &Size) override
    {
        Size.width = 100;
        Size.height = 30;
    }
    void draw_image(litehtml::uint_ptr, const litehtml::background_layer &, litehtml::uint_ptr,
                    const litehtml::clipping *) override {}
    void draw_solid_fill(litehtml::uint_ptr, const litehtml::background_layer &Layer,
                         const litehtml::web_color &Color, const litehtml::clipping *) override
    {
        char Text[128];
        int Alpha = (int)(Color.alpha * (Opacities.empty() ? 1 : Opacities.back()));

        if (Alpha == 0)
            return;
        snprintf(Text, sizeof(Text), "%d,%d %dx%d #%02x%02x%02x%02x;", (int)Layer.border_box.x, (int)Layer.border_box.y,
                 (int)Layer.border_box.width, (int)Layer.border_box.height, Color.red, Color.green, Color.blue,
                 Alpha);
        Fills += Text;
    }
    void draw_linear_gradient(litehtml::uint_ptr, const litehtml::background_layer &,
                              const litehtml::background_layer::linear_gradient &, const litehtml::clipping *) override {}
    void draw_radial_gradient(litehtml::uint_ptr, const litehtml::background_layer &,
                              const litehtml::background_layer::radial_gradient &, const litehtml::clipping *) override {}
    void draw_conic_gradient(litehtml::uint_ptr, const litehtml::background_layer &,
                             const litehtml::background_layer::conic_gradient &, const litehtml::clipping *) override {}
    void draw_borders(litehtml::uint_ptr, const litehtml::borders &, const litehtml::position &, bool,
                      const litehtml::clipping *) override {}
    void draw_combobox_marker(litehtml::uint_ptr, const litehtml::position &, const litehtml::web_color &,
                              const litehtml::clipping *) override {}
    void draw_checkbox_marker(litehtml::uint_ptr, const litehtml::position &, const litehtml::web_color &,
                              const litehtml::clipping *) override {}
    void set_caption(const char *) override {}
    void set_base_url(const char *) override {}
    void link(const std::shared_ptr<litehtml::document> &, const litehtml::element::ptr &) override {}
    void on_anchor_click(const char *, const litehtml::element::ptr &) override {}
    void on_mouse_event(const litehtml::element::ptr &, litehtml::mouse_event) override {}
    void set_cursor(const char *) override {}
    void transform_text(std::string &, litehtml::text_transform) override {}
    void import_css(std::string &, const std::string &, std::string &) override {}
    void push_opacity(litehtml::uint_ptr, float Opacity) override
    {
        Opacities.push_back(Opacities.empty() ? Opacity : Opacities.back() * Opacity);
    }
    void pop_opacity(litehtml::uint_ptr) override { Opacities.pop_back(); }
    void get_viewport(litehtml::position &Viewport) const override { Viewport = {0, 0, 1000, 600}; }
    litehtml::element::ptr create_element(const char *, const litehtml::string_map &,
                                          const std::shared_ptr<litehtml::document> &) override { return nullptr; }
    void get_media_features(litehtml::media_features &Media) const override
    {
        Media.type = litehtml::media_type_screen;
        Media.width = Media.device_width = 1000;
        Media.height = Media.device_height = 600;
        Media.color = 8;
        Media.resolution = 96;
    }
    void get_language(std::string &Language, std::string &) const override { Language = "en"; }
};

static litehtml::document::ptr
Load(TestContainer &Container, const std::string &Html)
{
    litehtml::document::ptr Document = litehtml::document::createFromString(Html, &Container,
                                                                              std::string(litehtml::master_css) + LNTWEB_PAGE_CSS);

    if (Document)
        Document->render(1000);
    return Document;
}

static void
Expect(const litehtml::document::ptr &Document, const char *Selector, int X, int Y, int Width, int Height, int Line)
{
    litehtml::element::ptr Element = Document ? Document->root()->select_one(Selector) : nullptr;
    litehtml::position Box;

    if (Element)
        Box = Element->get_placement();
    if (!Element || (X >= 0 && (int)Box.x != X) || (Y >= 0 && (int)Box.y != Y) || (Width >= 0 && (int)Box.width != Width) ||
        (Height >= 0 && (int)Box.height != Height))
    {
        printf("line %d: %s is at %d,%d %dx%d, expected %d,%d %dx%d\n", Line, Selector, (int)Box.x, (int)Box.y,
               (int)Box.width, (int)Box.height, X, Y, Width, Height);
        Failures++;
    }
}

#define EXPECT(Selector, X, Y, Width, Height) Expect(Document, Selector, X, Y, Width, Height, __LINE__)
#define PAGE(Body) "<!DOCTYPE html><html><head><style>body{margin:0}table{border-spacing:0}td{padding:0}</style></head><body>" \
                   Body "</body></html>"

static void
TestCenter(void)
{
    TestContainer Container;
    litehtml::document::ptr Document;

    Document = Load(Container, PAGE("<center><table><tr><td id=a>aaaaaaaaaa</td></tr></table></center>"));
    EXPECT("#a", 450, 0, 100, 20);
    Document = Load(Container, PAGE("<center><form><table><tr><td id=a>aaaaaaaaaa</td></tr></table></form></center>"));
    EXPECT("#a", 450, 0, 100, 20);
    Document = Load(Container, PAGE("<center><div id=a style='width:200px'>a</div></center>"));
    EXPECT("#a", 400, 0, 200, 20);
    Document = Load(Container, PAGE("<div align=center><div id=a style='width:200px'>a</div></div>"));
    EXPECT("#a", 400, 0, 200, 20);
    Document = Load(Container, PAGE("<div style='text-align:center'><div id=a style='width:200px'>a</div></div>"));
    EXPECT("#a", 0, 0, 200, 20);
    Document = Load(Container, PAGE("<center><div style='text-align:left'><div id=a style='width:200px'>a</div></div></center>"));
    EXPECT("#a", 0, 0, 200, 20);
    Document = Load(Container, PAGE("<center><table><tr><td width=300><div id=a style='width:100px'>a</div></td></tr></table></center>"));
    EXPECT("#a", 350, 0, 100, 20);
    Document = Load(Container, PAGE("<center><div id=a style='width:200px;margin-left:50px'>a</div></center>"));
    EXPECT("#a", 425, 0, 200, 20);
    Document = Load(Container, PAGE("<div align=CENTER><div id=a style='width:200px'>a</div></div>"));
    EXPECT("#a", 400, 0, 200, 20);
    Document = Load(Container, PAGE("<center><div id=a>a</div><div id=b style='width:1200px'>b</div></center>"));
    EXPECT("#a", 0, 0, 1000, 20);
    EXPECT("#b", 0, 20, 1200, 20);
    Document = Load(Container, PAGE("<table width=400><tr><td align=center><div id=a style='width:100px'>a</div></td></tr></table>"));
    EXPECT("#a", 150, 0, 100, 20);
    Document = Load(Container, PAGE("<center><p><img id=a src=a></p></center>"));
    EXPECT("#a", 450, -1, 100, 30);
}

static void
TestPercentColumns(void)
{
    TestContainer Container;
    litehtml::document::ptr Document;

    Document = Load(Container, PAGE("<table><tr><td id=a width='25%'>a</td><td id=b><div style='width:200px'>b</div></td>"
                                    "<td id=c width='25%'>c</td></tr></table>"));
    EXPECT("#a", 0, 0, 100, 20);
    EXPECT("#b", 100, 0, 200, 20);
    EXPECT("#c", 300, 0, 100, 20);
    Document = Load(Container, PAGE("<table><tr><td id=a width='25%'>aaaaaaaaaa</td><td id=b>b</td></tr></table>"));
    EXPECT("#a", 0, 0, 100, 20);
    EXPECT("#b", 100, 0, 300, 20);
    Document = Load(Container, PAGE("<table><tr><td id=a width='50%'>a</td><td id=b><div style='width:800px'>b</div></td>"
                                    "</tr></table>"));
    EXPECT("#a", 0, 0, 200, 20);
    EXPECT("#b", 200, 0, 800, 20);
    Document = Load(Container, PAGE("<div style='float:left'><table><tr><td id=a width='25%'>aaaaaaaaaa</td><td id=b>b</td></tr></table></div>"));
    EXPECT("#a", 0, 0, 100, 20);
    EXPECT("#b", 100, 0, 300, 20);
}

#define BOX "display:inline-block;width:100px;height:40px"

static void
TestInlineBlocks(void)
{
    TestContainer Container;
    litehtml::document::ptr Document;

    Document = Load(Container, PAGE("<div style='white-space:nowrap;width:150px'><b id=a style='" BOX "'></b>"
                                    "<b id=b style='" BOX "'></b></div>"));
    EXPECT("#a", 0, 0, 100, 40);
    EXPECT("#b", 100, 0, 100, 40);
    Document = Load(Container, PAGE("<div style='white-space:nowrap;width:150px'><b id=a style='" BOX "'></b> "
                                    "<b id=b style='" BOX "'></b></div>"));
    EXPECT("#b", 110, 0, 100, 40);
    Document = Load(Container, PAGE("<div style='width:150px'><b id=a style='" BOX "'></b><b id=b style='" BOX "'></b></div>"));
    EXPECT("#b", 0, -1, 100, 40);
    Document = Load(Container, PAGE("<div style='display:flex'><div id=c><b id=a style='" BOX "'></b>"
                                    "<b id=b style='" BOX "'></b></div></div>"));
    EXPECT("#b", 100, 0, 100, 40);
    EXPECT("#c", 0, 0, 200, -1);
    Document = Load(Container, PAGE("<div style='display:flex;float:right'><div id=c><b id=a style='" BOX "'></b>"
                                    "<b id=b style='" BOX "'></b></div></div>"));
    EXPECT("#c", 800, 0, 200, -1);
    EXPECT("#b", 900, 0, 100, 40);
    Document = Load(Container, PAGE("<div style='display:flex;float:right'><div id=c style='float:right'><b id=a style='" BOX "'></b>"
                                    "<b id=b style='" BOX "'></b></div></div>"));
    EXPECT("#c", 800, 0, 200, -1);
    EXPECT("#b", 900, 0, 100, 40);
    Document = Load(Container, PAGE("<div style='display:flex;float:right'><div id=c><div style='display:inline'><div id=a style='" BOX "'>"
                                    "</div></div><b id=b style='" BOX "'></b></div></div>"));
    EXPECT("#c", 800, 0, 200, -1);
    EXPECT("#a", 800, 0, 100, 40);
    EXPECT("#b", 900, 0, 100, 40);
    Document = Load(Container, PAGE("<div style='display:flex;float:right'><div id=c><b id=a style='" BOX ";margin:0 10px'></b>"
                                    "<b id=b style='" BOX ";box-sizing:border-box;width:auto;min-width:80px;padding:0 5px'>bb</b></div></div>"));
    EXPECT("#c", 800, 0, 200, -1);
    Document = Load(Container, PAGE("<div style='float:left' id=c><div style='display:inline'><div id=a style='display:inline-block'>"
                                    "<div style='width:100px;height:40px'></div></div></div><b id=b style='" BOX "'></b></div>"));
    EXPECT("#c", 0, 0, 200, -1);
    EXPECT("#a", 0, 0, 100, 40);
    EXPECT("#b", 100, 0, 100, 40);
    Document = Load(Container, PAGE("<span>a<div id=a>b</div>c</span>"));
    EXPECT("#a", 0, 20, 1000, 20);
    Document = Load(Container, PAGE("<div style='float:left' id=c><div style='min-width:80px'>bb</div></div>"));
    EXPECT("#c", 0, 0, 80, 20);
    Document = Load(Container, PAGE("<div style='float:left' id=c><div style='min-width:50%'>bb</div></div>"));
    EXPECT("#c", 0, 0, 20, 20);
    Document = Load(Container, PAGE("<div style='float:left' id=c><div style='min-width:10px'>bb</div></div>"));
    EXPECT("#c", 0, 0, 20, 20);
}

static void
TestNoScript(void)
{
    TestContainer Container;
    litehtml::document::ptr Document;

    Document = Load(Container, PAGE("<noscript>a</noscript><div id=a>a</div>"));
    EXPECT("#a", 0, 0, 1000, 20);
    Document = Load(Container, PAGE("<style>noscript{display:block}</style><noscript>a</noscript><div id=a>a</div>"));
    EXPECT("#a", 0, 0, 1000, 20);
}

static void
Painted(const char *Html, const char *Fills, int Line)
{
    TestContainer Container;
    litehtml::position Clip = {0, 0, 1000, 600};
    litehtml::document::ptr Document = Load(Container, Html);

    if (Document)
        Document->draw(0, 0, 0, &Clip);
    if (Container.Fills != Fills || !Container.Opacities.empty())
    {
        printf("line %d: painted %s expected %s\n", Line, Container.Fills.c_str(), Fills);
        Failures++;
    }
}

#define PAINTED(Body, Fills) Painted(PAGE(Body), Fills, __LINE__)
#define RED "width:10px;height:10px;background:#f00;"

static void
TestOpacity(void)
{
    PAINTED("<div style='" RED "'></div>", "0,0 10x10 #ff0000ff;");
    PAINTED("<div style='" RED "opacity:1'></div>", "0,0 10x10 #ff0000ff;");
    PAINTED("<div style='" RED "opacity:0'></div>", "");
    PAINTED("<div style='" RED "opacity:0%'></div>", "");
    PAINTED("<div style='" RED "opacity:-1'></div>", "");
    PAINTED("<div style='" RED "opacity:2'></div>", "0,0 10x10 #ff0000ff;");
    PAINTED("<div style='" RED "opacity:nonsense'></div>", "0,0 10x10 #ff0000ff;");
    PAINTED("<div style='" RED "opacity:.5'></div>", "0,0 10x10 #ff00007f;");
    PAINTED("<div style='" RED "opacity:50%'></div><div style='" RED "'></div>", "0,10 10x10 #ff0000ff;0,0 10x10 #ff00007f;");
    PAINTED("<div style='opacity:.5'><div style='" RED "opacity:.5'></div></div>", "0,0 10x10 #ff00003f;");
    PAINTED("<div style='opacity:0'><div style='" RED "opacity:1'></div></div>", "");
    PAINTED("<div style='opacity:0'><div style='" RED "position:absolute'></div></div>", "");
    PAINTED("<div style='opacity:.5'><b style='" RED "display:inline-block'></b></div>", "0,5 10x10 #ff00007f;");
    PAINTED("<style>#a{" RED "position:relative}#a:before{content:' ';position:absolute;top:0;left:0;width:100%;height:100%;"
            "background:#fff;opacity:0}</style><div id=a></div>", "0,0 10x10 #ff0000ff;");
}

static void
TestCalculatedColors(void)
{
    /* The expected values are those of Chromium 159 */
    static const struct { const char *Color; litehtml::web_color Expected; } Cases[] =
    {
        { "hsl(0deg, 0%, calc(var(--s) * 100%))", { 255, 255, 255 } },
        { "hsl(0deg, 0%, calc((1 - var(--s)) * 100%))", { 0, 0, 0 } },
        { "hsl(calc(60*2),100%,50%)", { 0, 255, 0 } },
        { "hsla(240,calc(1*100%),calc((75 - 25)*1%),calc(1/2))", { 0, 0, 255, 128 } },
        { "rgb(calc(250 + 5),calc(2*10),0)", { 255, 20, 0 } },
        { "rgba(1,2,3,min(.5,1))", { 1, 2, 3, 128 } },
        { "rgb(calc(50%*2),0%,0%)", { 255, 0, 0 } },
        { "rgb(calc(100*1) 20 30 / calc(50%))", { 100, 20, 30, 128 } },
        { "hsl(calc(120) calc(100%) calc(50%))", { 0, 255, 0 } },
        { "rgb(calc(300),calc(-5),0)", { 255, 0, 0 } },
        { "rgb(calc(1px*3),0,0)", { 18, 52, 86 } },
        { "rgb(calc(10%),0,0)", { 18, 52, 86 } },
        { "hsl(0,calc(5),50%)", { 18, 52, 86 } },
    };

    for (const auto &Case : Cases)
    {
        TestContainer Container;
        litehtml::document::ptr Document = Load(Container, std::string(
            "<!DOCTYPE html><style>p{--r:192;--g:38;--b:211;--p:calc(((var(--r)*.2126) + (var(--g)*.7152) + (var(--b)*.0722))/255);"
            "--s:max(0,min(calc((1/(.453 - var(--p)))),1));color:#123456}</style><p style='color:") + Case.Color + "'>a</p>");
        litehtml::web_color Color = Document->root()->select_one("p")->css().get_color();

        if (!(Color == Case.Expected))
        {
            printf("%s gave %d,%d,%d,%d\n", Case.Color, Color.red, Color.green, Color.blue, Color.alpha);
            Failures++;
        }
    }
}

static void
TestPrefixedMask()
{
    static const char *const Styles[] =
    {
        "mask-image:url(a);mask-repeat:no-repeat", "-webkit-mask-image:url(a);-webkit-mask-repeat:no-repeat",
        "-webkit-mask:url(a) no-repeat", "-WEBKIT-MASK:url(a) no-repeat",
        "-webkit-mask:url(b);mask:url(a) no-repeat",
    };

    for (const char *Style : Styles)
    {
        TestContainer Container;
        litehtml::document::ptr Document =
            Load(Container, "<div style='width:10px;height:10px;" + std::string(Style) + "'></div>");
        litehtml::position Clip(0, 0, 1000, 600);

        Document->draw(0, 0, 0, &Clip);
        if (Container.Masks != "a once;")
        {
            printf("mask \"%s\": \"%s\"\n", Style, Container.Masks.c_str());
            Failures++;
        }
    }
}

static void
TestGenericFaces()
{
    auto Is = [](const char *Family, const wchar_t *Expected)
    {
        const wchar_t *Face = lntweb::GenericFace(Family);
        return Face && !wcscmp(Face, Expected);
    };

    if (!Is("serif", L"Times New Roman") || !Is("sans-serif", L"Arial") || !Is("monospace", L"Courier New") ||
        lntweb::GenericFace("system-ui"))
    {
        printf("generic font families: wrong face\n");
        Failures++;
    }
}

static void
TestClearFields()
{
    TestContainer Container;
    litehtml::document::ptr Document =
        Load(Container, "<style>#a{opacity:0}#b{opacity:.5}</style><i id=a><b id=c>x</b></i><i id=b>x</i>");
    auto Clear = [&Document](const char *Selector) { return lntweb::IsClear(Document->root()->select_one(Selector)); };

    if (!Clear("#a") || !Clear("#c") || Clear("#b"))
    {
        printf("clear fields: %d %d %d, expected 1 1 0\n", Clear("#a"), Clear("#c"), Clear("#b"));
        Failures++;
    }
}

static void
TestLineBoxes()
{
    TestContainer Container;
    litehtml::document::ptr Document =
        Load(Container, PAGE("<div style='width:100px'>aaa <a id=a>bbbb cccc</a></div><div id=b style='padding:3px;border:5px solid'>b</div>"));
    auto Boxes = [&Document](const char *Selector) {
        std::string Text;
        for (const auto &Box : lntweb::LineBoxes(Document->root()->select_one(Selector)))
            Text += std::to_string((int)Box.x) + "," + std::to_string((int)Box.y) + "," + std::to_string((int)Box.width) + "," +
                    std::to_string((int)Box.height) + ";";
        return Text;
    };

    if (Boxes("#a") != "40,0,40,20;0,20,40,20;" || Boxes("#b") != "0,40,1000,36;")
    {
        printf("line boxes: %s and %s\n", Boxes("#a").c_str(), Boxes("#b").c_str());
        Failures++;
    }
}

static void
TestTextBoxes()
{
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container, PAGE(
        "<div id=a style='width:100px'>aaa <b data-lntid=5>bbbb</b> cc dddd</div><div id=b style='padding:3px'>b <i data-lntid=6>x</i></div><div id=c> </div>"));
    auto Boxes = [&Document](const char *Selector) {
        std::string Text;
        for (const auto &Row : lntweb::TextBoxes(Document->root()->select_one(Selector)))
            Text += Row.After + "@" + std::to_string((int)Row.Box.x) + "," + std::to_string((int)Row.Box.y) + "," +
                    std::to_string((int)Row.Box.width) + "," + std::to_string((int)Row.Box.height) + ";";
        return Text;
    };

    if (Boxes("#a") != "@0,0,40,20;5@0,20,70,20;" || Boxes("#b") != "@3,43,20,20;" || Boxes("#c") != "")
    {
        printf("text boxes: %s and %s and %s\n", Boxes("#a").c_str(), Boxes("#b").c_str(), Boxes("#c").c_str());
        Failures++;
    }
}

static void
Dump(const litehtml::element::ptr &Element, int Depth)
{
    litehtml::position Box = Element->get_placement();
    const char *Class = Element->get_attr("class", ""), *Id = Element->get_attr("id", "");

    if (Element->get_tagName()[0])
    {
        printf("%*s%s.%s#%s %d,%d %dx%d\n", Depth, "", Element->get_tagName(), Class, Id, (int)Box.x, (int)Box.y,
               (int)Box.width, (int)Box.height);
    }
    for (const auto &Child : Element->children())
        Dump(Child, Depth + 1);
}

#define CHECK(Condition) \
    do { if (!(Condition)) { printf("line %d: %s\n", __LINE__, #Condition); Failures++; } } while (0)

static litehtml::element::ptr
Find(const litehtml::document::ptr &Document, const char *Selector)
{
    return Document->root()->select_one(Selector);
}

static int
TopOf(const litehtml::document::ptr &Document, const char *Selector)
{
    return (int)Find(Document, Selector)->get_render_item()->get_scroll_top();
}

#define LONG_BOX(Id, Rest) "<div id=" Id " data-lntid=" Id " style='height:100px;overflow:auto'><div style='height:300px'>" Rest "</div></div>"

static void
TestWheel()
{
    using lntweb::WheelTarget;
    TestContainer Container;
    WheelTarget Wheel;
    litehtml::document::ptr Document = Load(Container, PAGE(LONG_BOX("a", LONG_BOX("b", "")) "<div style='height:2000px'></div>"));
    const lntweb::PagePoint Inner = { 10, 50, 10, 50 }, Below = { 10, 150, 10, 150 };

    CHECK(Wheel.Turn(Document, Inner, 0, 120, true, 1000) == WheelTarget::Result::Box);
    CHECK(TopOf(Document, "#b") == 120 && TopOf(Document, "#a") == 0);
    CHECK(Wheel.Turn(Document, Inner, 0, 120, true, 1100) == WheelTarget::Result::Box);
    CHECK(TopOf(Document, "#b") == 200 && TopOf(Document, "#a") == 0);
    CHECK(Wheel.Turn(Document, Inner, 0, 120, true, 1200) == WheelTarget::Result::Nothing);
    CHECK(Wheel.Turn(Document, Inner, 0, 120, true, 2600) == WheelTarget::Result::Nothing);
    CHECK(TopOf(Document, "#a") == 0);
    CHECK(Wheel.Turn(Document, Inner, 0, 120, true, 2601) == WheelTarget::Result::Box);
    CHECK(TopOf(Document, "#a") == 120);

    Wheel.End();
    CHECK(Wheel.Turn(Document, Below, 0, 120, true, 5000) == WheelTarget::Result::Page);
    CHECK(Wheel.Turn(Document, Inner, 0, -120, true, 5100) == WheelTarget::Result::Page);
    CHECK(Wheel.Turn(Document, Inner, 0, -120, false, 5200) == WheelTarget::Result::Nothing);
    Wheel.Move(Document, Inner, 5150);
    CHECK(Wheel.Turn(Document, Inner, 0, -120, true, 5260) == WheelTarget::Result::Page);
    Wheel.Move(Document, Inner, 5400);
    CHECK(Wheel.Turn(Document, Inner, 0, -20, true, 5499) == WheelTarget::Result::Page);
    Wheel.Move(Document, Inner, 5600);
    CHECK(Wheel.Turn(Document, Inner, 0, -20, true, 5700) == WheelTarget::Result::Box);
    CHECK(TopOf(Document, "#a") == 100);
    Wheel.Move(Document, Below, 5710);
    CHECK(Wheel.Turn(Document, Below, 0, 120, true, 5720) == WheelTarget::Result::Page);

    Wheel.End();
    Document = Load(Container, PAGE("<div id=h style='height:100px;overflow:hidden'><div style='height:300px'></div></div>"
                                    "<div id=x style='width:200px;height:50px;overflow:auto'><div style='width:500px'>a</div></div>"));
    CHECK(Wheel.Turn(Document, Inner, 0, 120, false, 9000) == WheelTarget::Result::Nothing);
    CHECK(Wheel.Turn(Document, { 10, 110, 10, 110 }, 0, 120, false, 9000) == WheelTarget::Result::Nothing);
    CHECK(Wheel.Turn(Document, { 10, 110, 10, 110 }, 120, 0, false, 9000) == WheelTarget::Result::Box);
    CHECK((int)Find(Document, "#x")->get_render_item()->get_scroll_left() == 120);
}

static void
TestWheelNesting()
{
    static const char *const Styles[] = { "", "float:left;width:300px", "position:absolute;width:300px", "position:relative",
                                          "display:inline-block;width:300px" };

    for (const char *Outer : Styles)
    {
        for (const char *Inner : Styles)
        {
            TestContainer Container;
            lntweb::WheelTarget Wheel;
            std::string Html = std::string("<!DOCTYPE html><style>body{margin:0}div{height:100px;overflow:auto}p{height:300px;margin:0}</style>"
                                           "<div id=a style='") + Outer + "'><div id=b style='" + Inner + "'><p>b</p></div><p>a</p></div>";
            litehtml::document::ptr Document = Load(Container, Html);

            Find(Document, "#b")->v_scroll(200);
            bool Moved = Wheel.Turn(Document, { 10, 50, 10, 50 }, 0, 50, true, 1000) == lntweb::WheelTarget::Result::Box;
            if (!Moved || TopOf(Document, "#a") != 50)
            {
                printf("line %d: the outer box (%s) does not scroll over the inner one (%s)\n", __LINE__, Outer, Inner);
                Failures++;
            }
        }
    }
}

static void
TestBoxPositions()
{
    TestContainer Container;
    lntweb::BoxPositions Places;
    const char *const Page = PAGE(LONG_BOX("a", ""));
    litehtml::document::ptr Document = Load(Container, Page);

    Find(Document, "#a")->v_scroll(80);
    Places.Save(Document);
    Document = Load(Container, Page);
    CHECK(TopOf(Document, "#a") == 0);
    Places.Restore(Document);
    CHECK(TopOf(Document, "#a") == 80);
    Document = Load(Container, PAGE("<div data-lntid=a id=a style='display:none'></div>"));
    Places.Restore(Document);
    Places.Save(Document);
    Document = Load(Container, Page);
    Places.Restore(Document);
    CHECK(TopOf(Document, "#a") == 80);
    Document = Load(Container, PAGE("<div data-lntid=a id=a style='height:100px;overflow:auto'><div style='height:135px'></div></div>"));
    Places.Restore(Document);
    CHECK(TopOf(Document, "#a") == 35);
    Places.Save(Document);
    Document = Load(Container, Page);
    Places.Restore(Document);
    CHECK(TopOf(Document, "#a") == 35);
    Find(Document, "#a")->v_scroll(-35);
    Places.Save(Document);
    Document = Load(Container, Page);
    Places.Restore(Document);
    CHECK(TopOf(Document, "#a") == 0);
}

static void
TestVisiblePart()
{
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container,
        PAGE("<div id=a style='height:100px;overflow:auto'><div style='height:300px'>"
             "<div id=f style='margin-top:80px;height:40px;width:200px'></div><div id=p style='position:absolute;top:150px;height:10px;width:10px'></div>"
             "</div></div>"));
    litehtml::element::ptr Field = Find(Document, "#f"), Outside = Find(Document, "#p");
    auto Part = [](const litehtml::element::ptr &Element) { return lntweb::VisiblePart(Element, Element->get_placement()); };

    CHECK((int)Part(Field).y == 80 && (int)Part(Field).height == 20 && (int)Part(Field).width == 200);
    CHECK((int)Part(Outside).height == 10);
    Find(Document, "#a")->v_scroll(50);
    CHECK((int)Part(Field).y == 30 && (int)Part(Field).height == 40);
    Find(Document, "#a")->v_scroll(50);
    CHECK((int)Part(Field).y == 0 && (int)Part(Field).height == 20);
    Find(Document, "#a")->v_scroll(50);
    CHECK((int)Part(Field).height == 0);
}

static void
TestBodyScroll()
{
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container,
        "<!DOCTYPE html><style>html,body{height:100%;margin:0}body{overflow:auto}</style><div id=a style='height:900px'></div>");

    CHECK((int)Document->height() == 900);
    CHECK((int)Find(Document, "body")->v_scroll(10) == 0);
    Document = Load(Container, "<!DOCTYPE html><style>html{overflow:hidden}body{margin:0;height:300px;overflow:auto}</style>"
                               "<div id=a style='height:900px'></div>");
    CHECK((int)Find(Document, "body")->v_scroll(10) == 10);
    Document = Load(Container, "<!DOCTYPE html><style>html,body{height:100%;margin:0}body{overflow:hidden}</style>"
                               "<div id=a style='height:900px'></div>");
    CHECK((int)Document->height() == 600);
}

static std::string
AreaOf(const litehtml::document::ptr &Document, const lntweb::ScrollAreas &Areas, const char *Selector)
{
    auto Found = Areas.find(Find(Document, Selector).get());
    char Text[128];

    if (Found == Areas.end())
        return "none";
    const lntweb::ScrollArea &Area = Found->second;
    snprintf(Text, sizeof(Text), "%g,%g,%g,%g", Area.ClientWidth, Area.ClientHeight, Area.ScrollWidth, Area.ScrollHeight);
    return Text;
}

/* Edge 159 on Windows 11 gives these sizes for the same boxes */
static void
TestScrollAreas()
{
    static const struct { const char *Selector, *Wanted; } Checks[] =
    {
        { "#wrap", "100,40,100,40" }, { "#nowrap", "50,20,180,20" }, { "#abs", "50,20,50,20" },
        { "#rel", "50,20,310,205" }, { "#outer", "50,20,50,20" }, { "#neg", "50,20,50,20" },
        { "#bord", "58,28,84,94" }, { "#inl", "none" }, { "#none", "none" }, { "#sc", "100,50,100,100" },
        { "#mid", "100,60,100,210" }, { "#b", "220,120,620,520" }, { "#h", "100,50,100,200" },
    };
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container, PAGE(
        "<div id=wrap style='width:100px'>some words that wrap</div>"
        "<div id=nowrap style='width:50px;height:20px;line-height:20px;white-space:nowrap;overflow:hidden'>"
        "<i style='display:inline-block;width:180px;height:10px'></i></div>"
        "<div id=abs style='width:50px;height:20px'><div style='position:absolute;width:300px;height:300px'></div></div>"
        "<div id=rel style='position:relative;width:50px;height:20px'>"
        "<div style='position:absolute;left:10px;top:5px;width:300px;height:200px'></div></div>"
        "<div id=outer style='width:50px;height:20px'><div style='width:40px;height:10px;overflow:hidden'>"
        "<div style='width:300px;height:300px'></div></div></div>"
        "<div id=neg style='width:50px;height:20px'>"
        "<div style='margin-left:-30px;margin-top:-5px;width:20px;height:10px'></div></div>"
        "<div id=bord style='width:50px;height:20px;border:3px solid;padding:4px'><div style='width:80px;height:90px'></div></div>"
        "<span id=inl style='border:2px solid'>x</span><div id=none style='display:none'></div>"
        "<div id=sc data-lntid=1 style='width:100px;height:50px;overflow:auto;position:relative'><div style='height:40px'></div>"
        "<div id=mid data-lntid=2 style='height:60px;overflow:auto'><p style='margin:0;height:200px'>d</p>"
        "<p style='margin:0;height:10px'></p></div></div>"
        "<div id=b style='width:200px;height:100px;overflow:auto;border:5px solid;padding:10px'>"
        "<div style='width:600px;height:500px'></div></div>"
        "<div id=h style='width:100px;height:50px;overflow:hidden'><div style='height:200px'></div></div>"));

    for (int Scrolled = 0; Scrolled < 2; Scrolled++)
    {
        lntweb::ScrollAreas Areas = lntweb::MeasureScrollAreas(Document);

        for (const auto &Check : Checks)
        {
            std::string Area = AreaOf(Document, Areas, Check.Selector);
            if (Area != Check.Wanted)
            {
                printf("%s is %s, not %s\n", Check.Selector, Area.c_str(), Check.Wanted);
                Failures++;
            }
        }
        const lntweb::ScrollArea &Outer = Areas[Find(Document, "#sc").get()], &Inner = Areas[Find(Document, "#mid").get()];
        CHECK(Outer.Left == 0 && Outer.Top == (Scrolled ? 15 : 0));
        CHECK(Inner.Left == 0 && Inner.Top == (Scrolled ? 20 : 0));
        Find(Document, "#sc")->v_scroll(15);
        Find(Document, "#mid")->v_scroll(20);
    }
}

static void
TestMovedBoxes()
{
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container, PAGE(LONG_BOX("a", "") LONG_BOX("b", "")));
    lntweb::BoxPositions Places;

    Places.Save(Document);
    CHECK(Places.TakeMoved().empty());
    Find(Document, "#b")->v_scroll(30);
    Places.Save(Document);
    CHECK(Places.TakeMoved() == std::vector<std::string>{ "b" });
    CHECK(Places.TakeMoved().empty());
    Places.Save(Document);
    CHECK(Places.TakeMoved().empty());
    Find(Document, "#b")->v_scroll(-30);
    Places.Save(Document);
    CHECK(Places.TakeMoved() == std::vector<std::string>{ "b" });
}

/* Edge 159 on Windows 11 makes the frame as wide as the button */
static void
TestButtonFrame()
{
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container, PAGE(
        "<span id=f style='display:inline-block'><input id=b type=submit value=Search style='height:60px'></span>"
        "<span id=g style='display:inline-block'><input id=c type=submit value=Search></span>"));
    litehtml::pixel_t Width = Find(Document, "#c")->get_placement().width;

    CHECK(Width.value() > 0 && Find(Document, "#b")->get_placement().width == Width);
    CHECK(Find(Document, "#f")->get_placement().width == Find(Document, "#g")->get_placement().width);
}

/* Edge 159 on Windows 11 moves this far for the same keys */
static void
TestKeys()
{
    static const struct { int Code, Keys, Left, Top; } Checks[] =
    {
        { 0x28, 0, 0, 390 }, { 0x26, 0, 0, 310 }, { 0x27, 0, 40, 350 }, { 0x25, 0, 0, 350 }, { 0x22, 0, 0, 612 },
        { 0x21, 0, 0, 88 }, { 0x20, 0, 0, 612 }, { 0x20, 1, 0, 88 }, { 0x23, 0, 0, 700 }, { 0x24, 0, 0, 0 },
        { 0x23, 2, 0, 700 }, { 0x24, 2, 0, 0 }, { 0x28, 2, 0, 350 }, { 0x28, 1, 0, 350 }, { 0x22, 1, 0, 350 },
        { 0x41, 0, 0, 350 },
    };
    TestContainer Container;
    lntweb::KeyTarget Target;
    int Right = 0, Down = 0;
    litehtml::document::ptr Document = Load(Container, PAGE(
        "<div id=b data-lntid=b style='width:200px;height:300px;overflow:auto'><div style='width:900px;height:1000px'>"
        "<div id=i style='height:100px;overflow:auto'><div style='height:150px'></div></div></div></div>"
        "<div style='height:3000px'></div>"));
    std::shared_ptr<litehtml::render_item> Box = Find(Document, "#b")->get_render_item();

    CHECK(!Target.Press(0x28, 0));
    Target.Click(Document, { 100, 200, 100, 200 });
    for (const auto &Check : Checks)
    {
        Box->h_scroll(-1000);
        Box->v_scroll(-1000);
        Box->v_scroll(350);
        bool Moved = Target.Press(Check.Code, Check.Keys);
        CHECK(Moved == (Check.Left != 0 || Check.Top != 350));
        if ((int)Box->get_scroll_left() != Check.Left || (int)Box->get_scroll_top() != Check.Top)
        {
            printf("key %x with %d scrolls to %d,%d\n", Check.Code, Check.Keys, (int)Box->get_scroll_left(),
                   (int)Box->get_scroll_top());
            Failures++;
        }
    }
    Box->v_scroll(1000);
    CHECK(!Target.Press(0x28, 0) && !Target.Press(0x23, 0));
    Box->v_scroll(-1000);
    Target.Click(Document, { 100, 50, 100, 50 });
    CHECK(Target.Press(0x23, 0) && TopOf(Document, "#i") == 50 && TopOf(Document, "#b") == 0);
    CHECK(Target.Press(0x28, 0) && TopOf(Document, "#i") == 50 && TopOf(Document, "#b") == 40);
    Target.Click(Document, { 100, 400, 100, 400 });
    CHECK(!Target.Press(0x28, 0) && TopOf(Document, "#b") == 40);
    CHECK(lntweb::KeyDistance(0x22, 0, 608, Right, Down) && Right == 0 && Down == 532);
    CHECK(lntweb::KeyDistance(0x26, 0, 608, Right, Down) && Right == 0 && Down == -40);
    CHECK(!lntweb::KeyDistance(0x26, 4, 608, Right, Down));
}

static void
TestPlainFields()
{
    static const struct { const char *Style; int Radius; } Checks[] =
    {
        { "", 3 }, { "width:90px;color:red", 3 }, { "background:#eee", 0 }, { "border:0", 0 }, { "border-color:#777", 0 },
        { "border-left-width:2px", 0 }, { "border-radius:9px", 9 }, { "border:0;border-radius:9px", 9 },
        { "background-image:url(a.png)", 0 },
    };

    for (const auto &Check : Checks)
    {
        TestContainer Container;
        litehtml::document::ptr Document = Load(Container, PAGE("<button id=b>x</button><input id=t type=text>"));

        for (const char *Id : { "#b", "#t" })
        {
            litehtml::element::ptr Field = Find(Document, Id);
            Field->set_attr("style", Check.Style);
            Document->root()->refresh_styles();
            Field->parse_attributes();
            Field->compute_styles();
            lntweb::RoundPlainField(Field->css());
            CHECK(Field->css().get_borders().radius.top_left_x.val() == Check.Radius);
        }
    }
}

static void
TestColorBehind()
{
    TestContainer Container;
    litehtml::document::ptr Document = Load(Container, PAGE(
        "<input id=a><div style='background:#123456'><input id=b style='background:transparent'>"
        "<input id=c style='background:rgba(255,255,255,0.4)'></div><input id=d style='background:transparent'>"));

    CHECK(lntweb::ColorBehind(Find(Document, "#a")) == litehtml::web_color(255, 255, 255));
    CHECK(lntweb::ColorBehind(Find(Document, "#b")) == litehtml::web_color(0x12, 0x34, 0x56));
    CHECK(lntweb::ColorBehind(Find(Document, "#c")) == litehtml::web_color(113, 133, 154));
    CHECK(lntweb::ColorBehind(Find(Document, "#d")) == litehtml::web_color(255, 255, 255));
}

static void
TestDialogs(void)
{
    static const char Shut[] = "<p id=a>a</p><div data-lnt-box=shut style='display:block'>b</div><dialog data-lnt-box=closed>c</dialog><p id=d>d</p>";
    TestContainer Container;
    litehtml::document::ptr Document;

    Document = Load(Container, std::string("<!DOCTYPE html><style>body,p{margin:0}</style>") + Shut);
    EXPECT("#a", 0, 0, 1000, 20);
    EXPECT("#d", 0, 20, 1000, 20);
    Document = Load(Container, PAGE("<details data-lnt-box=block><summary id=a data-lnt-box=block>a</summary><div id=b>b</div></details>"));
    EXPECT("#a", 0, 0, 1000, 20);
    EXPECT("#b", 0, 20, 1000, 20);
    Document = Load(Container, PAGE("<div>a</div><dialog id=a data-lnt-box=open><div>aaaaaaaaaa</div></dialog><div id=b>b</div>"));
    EXPECT("#a", 450, 39, 100, 20);
    EXPECT("#b", 0, 20, 1000, 20);
    Document = Load(Container, PAGE("<dialog id=a data-lnt-box=modal><div>aaaaaaaaaa</div></dialog>"));
    EXPECT("#a", 450, 290, 100, 20);
    Document = Load(Container, PAGE("<style>#a{width:400px;height:200px}</style><dialog id=a data-lnt-box=modal>a</dialog>"));
    EXPECT("#a", 300, 200, 400, 200);
    Document = Load(Container, PAGE("<style>#a{margin:0;padding:0;border:0;top:10px;left:20px;right:auto;bottom:auto}</style>"
                                    "<dialog id=a data-lnt-box=modal><div>aaaaaaaaaa</div></dialog>"));
    EXPECT("#a", 20, 10, 100, 20);
}

static void
TestStyleMedia(void)
{
    static const struct { const char *Media; int Height; } Cases[] = {
        { "print", 30 }, { "screen", 60 }, { "'(max-width:500px)'", 30 }, { "'(min-width:500px)'", 60 }, { "''", 60 },
    };
    TestContainer Container;
    litehtml::document::ptr Document;

    for (const auto &Case : Cases)
    {
        Document = Load(Container, std::string("<!DOCTYPE html><style>body{margin:0}#a{height:30px}</style><style media=") + Case.Media +
                                   ">#a{height:60px}</style><div id=a>a</div>");
        EXPECT("#a", 0, 0, 1000, Case.Height);
    }
}

static void
Fail(int Line, const char *Text)
{
    printf("line %d: %s\n", Line, Text);
    Failures++;
}

struct SheetStore
{
    std::shared_ptr<const litehtml::parsed_stylesheets> Kept;
    int Colors = 0;
    std::shared_ptr<litehtml::selector_matches> Matches;
};

class StoreContainer : public TestContainer
{
public:
    SheetStore &Store;
    int Width;

    StoreContainer(SheetStore &Shared, int ViewWidth) : Store(Shared), Width(ViewWidth) {}
    std::string resolve_color(const std::string &Name) const override
    {
        if (Name != "testcolor")
            return "";
        Store.Colors++;
        return "#123456";
    }
    std::shared_ptr<const litehtml::parsed_stylesheets> get_parsed_stylesheets() { return Store.Kept; }
    void keep_parsed_stylesheets(const std::shared_ptr<const litehtml::parsed_stylesheets> &Parsed) { Store.Kept = Parsed; }
    std::shared_ptr<litehtml::selector_matches> exchange_selector_matches(const std::shared_ptr<litehtml::selector_matches> &Matches)
    {
        return std::exchange(Store.Matches, Matches);
    }
    void import_css(std::string &Text, const std::string &, std::string &) override { Text = "#a{height:90px}"; }
    void get_media_features(litehtml::media_features &Media) const override
    {
        TestContainer::get_media_features(Media);
        Media.width = (litehtml::pixel_t)Width;
    }
};

static void
TestSharedSheets(void)
{
#define SHEET "<!DOCTYPE html><style>@layer low,high;@layer high{#a{height:30px}}@layer low{#a{height:40px}}" \
              "body,div{margin:0}#a{color:testcolor}@media (max-width:500px){#b{height:70px}}</style>"
    SheetStore Store;
    StoreContainer Wide(Store, 1000), Narrow(Store, 400), Later(Store, 1000);
    litehtml::document::ptr Document = Load(Wide, SHEET "<div id=a>a</div><div id=b>b</div>"), Other;
    int Colors = Store.Colors;

    if (Colors < 1)
        Fail(__LINE__, "the color of the sheet was not read");
    EXPECT("#a", 0, 0, 1000, 30);
    EXPECT("#b", 0, 30, 1000, 20);
    Other = Load(Narrow, SHEET "<div id=b>b</div><div id=a>a</div>");
    if (Store.Colors != Colors)
        Fail(__LINE__, "the same style sheet was parsed again");
    std::swap(Document, Other);
    EXPECT("#b", 0, 0, 1000, 70);
    EXPECT("#a", 0, 70, 1000, 30);
    std::swap(Document, Other);
    if (Document->media_changed())
        Fail(__LINE__, "the media of another document changed this one");
    Document->render(1000);
    EXPECT("#b", 0, 30, 1000, 20);
    Wide.Width = 300;
    if (!Document->media_changed())
        Fail(__LINE__, "a media query did not follow its document");
    Document->render(1000);
    EXPECT("#b", 0, 30, 1000, 70);
    Document.reset();
    Store.Kept.reset();
    Narrow.Width = 1000;
    if (!Other->media_changed())
        Fail(__LINE__, "a media query ended with another document");
    Other->render(1000);
    std::swap(Document, Other);
    EXPECT("#b", 0, 0, 1000, 20);
    EXPECT("#a", 0, 20, 1000, 30);

    Document = Load(Later, SHEET "<style>#a{height:50px}</style><div id=a>a</div>");
    EXPECT("#a", 0, 0, 1000, 50);
    Document = Load(Later, SHEET "<style>#a{height:60px}</style><div id=a>a</div>");
    EXPECT("#a", 0, 0, 1000, 60);

    Store.Kept.reset();
    Document = Load(Later, "<!DOCTYPE html><style>@import 'x.css';body{margin:0}</style><div id=a>a</div>");
    EXPECT("#a", 0, 0, 1000, 90);
    if (Store.Kept)
        Fail(__LINE__, "a sheet with an import was kept");
#undef SHEET
}

/* A page that is laid out keeps its layout until its size, a media query or a style changes */
static void
TestLaidOutOnce(void)
{
    SheetStore Store;
    StoreContainer Container(Store, 1000);
    litehtml::document::ptr Document = Load(Container,
        "<!DOCTYPE html><style>body{margin:0}#a{height:10px}#a:hover{height:30px}#b{height:20px}"
        "@media (max-width:500px){#b{height:40px}}</style><div id=a></div><div id=b></div>");

    lntweb::LayOut(*Document, 800);
    uint64_t Generation = Document->layout_generation();
    lntweb::LayOut(*Document, 800);
    CHECK(Document->layout_generation() == Generation);
    EXPECT("#b", 0, 10, 800, 20);
    lntweb::LayOut(*Document, 600);
    CHECK(Document->layout_generation() != Generation);
    EXPECT("#b", 0, 10, 600, 20);
    Document->on_mouse_over(5, 5, 5, 5, [](const litehtml::position &) {});
    lntweb::LayOut(*Document, 600);
    EXPECT("#b", 0, 30, 600, 20);
    Container.Width = 400;
    lntweb::LayOut(*Document, 600);
    EXPECT("#b", 0, 30, 600, 40);
}

/* Edge 159 on Windows 11 is as wide for both */
static void
TestGeneratedOnce(void)
{
    static const char *const Selectors[] = { "#a", ":not(.b)", ":first-child", "*:not(.b)", "#a:not(.b)" };
    TestContainer Container;
    litehtml::document::ptr Document;

    for (const char *Selector : Selectors)
        for (const char *Side : { "before", "after" })
        {
            Document = Load(Container, std::string("<!DOCTYPE html><style>body{margin:0}div{float:left}") + Selector + "::" + Side +
                                       "{content:'xx'}</style><html class=b><body class=b><div id=a>a</div>");
            EXPECT("#a", 0, 0, 30, 20);
        }
}

/* The texts are those of Edge 159 on Windows 11, at both widths */
static void
TestGeneratedContent(void)
{
    static const struct { const char *Rules, *Style, *Text; } Cases[] =
    {
        { "p{counter-increment:n}p{color:red}p::before{content:counter(n)}", "", "1-2-3-" },
        { "p{counter-increment:n}p{color:red}p::before{content:counter(n)}", "counter-increment:n 3", "1-4-5-" },
        { "p::before{counter-increment:n;content:counter(n)}p::before{color:red}", "", "1-2-3-" },
        { "p::before{counter-increment:n;content:counter(n)}p::before{color:red}", "counter-increment:n 3", "1-5-6-" },
        { "p{counter-increment:n}@media(max-width:500px){p{color:red}}p::before{content:counter(n)}", "", "1-2-3-" },
        { "p{counter-increment:n 2}#q{counter-increment:n 5}p::before{content:counter(n)}", "", "2-7-9-" },
        { "#q{display:none}p{counter-increment:n}p::before{content:counter(n)}", "", "1-2-" },
        { "p{counter-reset:m 4;counter-increment:n m}p::before{content:counter(n)'/'counter(m)}", "", "1/5-2/5-3/5-" },
        { "p{counter-increment:n!important}p{counter-increment:n 4}p::before{content:counter(n)}", "counter-increment:n 3", "1-2-3-" },
        { "p::before{content:counter(n)}#q{counter-increment:n 3}", "", "0-3-3-" },
        { "p::before{content:'x'!important}p::before{content:'yyy'}", "", "x-x-x-" },
        { "body{--c:'xx'}p::before{content:var(--c)}", "", "xx-xx-xx-" },
        { "p::before{--c:'z';content:var(--c)}#q::before{--c:'w'}", "", "z-w-z-" },
        { "body{--n:none}p::before{content:'x'}#q::before{content:var(--n)}", "", "x--x-" },
        { "p::before{content:var(--u)}", "", "---" },
        { "p::before{content:var(--u,'xx')}", "", "xx-xx-xx-" },
        { "p::before{content:open-quote attr(id)}p::after{content:close-quote}p{quotes:'<' '>' '[' ']'}", "", "<-><q-><->" },
    };

    for (const auto &Case : Cases)
    {
        SheetStore Store;
        StoreContainer Container(Store, 1000);
        litehtml::document::ptr Document = Load(Container, std::string("<!DOCTYPE html><style>body{counter-reset:n}") + Case.Rules +
                                                               "</style><p>-</p><p id=q style='" + Case.Style + "'>-</p><p>-</p>");

        for (int Width : { 1000, 400 })
        {
            std::string Text;

            Container.Width = Width;
            Document->media_changed();
            for (const auto &Element : Document->root()->select_all("p"))
                if (Element->css().get_display() != litehtml::display_none)
                    Element->get_text(Text);
            if (Text != Case.Text)
            {
                printf("%d wide: %s instead of %s with %s\n", Width, Text.c_str(), Case.Text, Case.Rules);
                Failures++;
            }
        }
    }
}

/* A letter is 10 pixels wide. Edge 159 on Windows 11 gives the same numbers of letters and pixels, with :checked instead of :hover */
static void
TestGeneratedRules(void)
{
    static const struct { const char *Rules; int Wide, Narrow; } Cases[] =
    {
        { ".k::before{content:'x';padding-left:9px}*::before{padding-left:3px}", 29, 29 },
        { "*::before{padding-left:3px}.k::before{content:'x';padding-left:9px}", 29, 29 },
        { ".k::before{content:'x';padding-left:9px}::before{padding-left:3px;padding-right:5px}", 34, 34 },
        { ".k::before{content:'x'}*::before{padding-left:3px;color:red}", 23, 23 },
        { "*::before{content:'x'}", 20, 20 },
        { "::after{content:'xx'}", 30, 30 },
        { "::before{content:'x'}.k::before{content:none}", 10, 10 },
        { "#a::before{content:none}.k::before{content:'x'}", 10, 10 },
        { ".k::before{padding-left:9px}#a::before{content:'x'}", 29, 29 },
        { ".k::before{content:none;padding-left:4px}.k::before{content:'x'}", 24, 24 },
        { ".k::after{content:'x'}*::after{content:'yy'}", 20, 20 },
        { "body>::before{content:'x'}", 20, 20 },
        { "div>::before{content:'x'}", 10, 10 },
        { ".k ::before{content:'x'}", 10, 10 },
        { "body ::before{content:'x'}", 20, 20 },
        { "::before{--c:'xx'}.k::before{content:var(--c)}", 30, 30 },
        { "@media(max-width:500px){.k::before{content:'x';padding-left:27px}}", 10, 47 },
        { "@media(max-width:500px){.k::after{content:'x'}}.k::after{padding-left:7px}", 10, 27 },
        { "@media(min-width:500px){.k::before{content:'x';padding-left:27px}}", 47, 10 },
        { ".k::before{content:'x'}@media(max-width:500px){.k::before{content:none}}", 20, 10 },
        { "@media(max-width:500px){.k::before{content:'x'}}*::before{padding-left:3px}", 10, 23 },
        { "@media(max-width:500px){::before{content:'x'}}", 10, 20 },
    };
    static const struct { const char *Rules; int Away, Over; } Hovers[] =
    {
        { ".k:hover::before{content:'x';padding-left:4px}", 10, 24 },
        { ".k:hover::after{content:'x'}", 10, 20 },
        { ".k::before{content:'x'}.k:hover::before{padding-left:4px}", 20, 24 },
        { ".k:hover::before{padding-left:4px}.k::before{content:'x'}", 20, 24 },
        { ".k::before{content:'x'}.k:hover::before{content:none}", 20, 10 },
        { ".k::before{content:'x'}.k:hover::before{content:'yyy'}", 20, 40 },
        { ".k:hover::before{color:red}.k::before{padding-left:3px}", 10, 10 },
    };
    const auto Page = [](const char *Rules)
    {
        return std::string("<!DOCTYPE html><style>body{margin:0}div{float:left}") + Rules + "</style><div id=a class=k>a</div>";
    };
    const auto Nothing = [](const litehtml::position &) {};
    litehtml::document::ptr Document;

    for (const auto &Case : Cases)
    {
        SheetStore Store;
        StoreContainer Container(Store, 1000);

        Document = Load(Container, Page(Case.Rules));
        for (int Width : { 1000, 400, 1000 })
        {
            Container.Width = Width;
            Document->media_changed();
            Document->render(1000);
            EXPECT("#a", 0, -1, Width == 400 ? Case.Narrow : Case.Wide, 20);
        }
        Document.reset();
    }
    for (const char *Tag : { "br", "wbr" })
    {
        TestContainer Container;

        Document = Load(Container, std::string("<!DOCTYPE html><style>body{margin:0}#a{float:left}") + Tag + "::before{content:'xxx'}</style><div id=a>a<" + Tag + "></div>");
        EXPECT("#a", 0, 0, 10, 20);
        Document.reset();
    }
    for (const auto &Case : Hovers)
    {
        TestContainer Container;

        Document = Load(Container, Page(Case.Rules));
        EXPECT("#a", 0, 0, Case.Away, 20);
        Document->on_mouse_over(5, 5, 5, 5, Nothing);
        EXPECT("#a", 0, 0, Case.Over, 20);
        Document->on_mouse_leave(Nothing);
        EXPECT("#a", 0, 0, Case.Away, 20);
        Document.reset();
    }
}

static size_t
Looks(const SheetStore &Store)
{
    return Store.Matches ? Store.Matches->size() : 0;
}

/* Only what a change can reach is matched against the rules again */
static void
TestMatchesOnce(void)
{
#define SHEET "<!DOCTYPE html><style>.on p{height:30px}.box>p.x{color:red}[data-s] i{margin:0}.q+.z{color:red}</style>"
    static const struct { const char *Page; size_t Looked; } Pages[] = {
        { "<body class=top><div class=box data-n=1><p>a</p></div><div class=box data-n=2><p>b</p></div>", 5 },
        { "<body class=top><div class=box data-n=3><p>a</p></div><div class='box new'><p>b</p><p>c</p></div>", 0 },
        { "<body class=top2><div class=box><p>a</p></div>", 0 },
        { "<body class=top><div class=box><p>a</p></div><div class='box on'><p>b</p></div>", 1 },
        { "<body class=top><div class=box><p>a</p><p class=x>b</p></div>", 1 },
        { "<body class=top><div class=box data-s><p>a</p></div>", 1 },
        { "<body class=on><div class=box><p>a</p></div>", 2 },
    };
    SheetStore Store;
    StoreContainer Container(Store, 1000);
    size_t Before = 0;

    for (const auto &Page : Pages)
    {
        litehtml::document::ptr Document = Load(Container, std::string(SHEET) + Page.Page);
        size_t Now = Looks(Store);

        if (&Page == Pages)
            Before = Now > Page.Looked ? Now - Page.Looked : 0;
        if (Now != Before + Page.Looked)
        {
            printf("%s: %d elements looked up, not %d\n", Page.Page, (int)(Now - Before), (int)Page.Looked);
            Failures++;
        }
        Before = Now;
    }
#undef SHEET
    Store = SheetStore();
    for (int Height : { 20, 30, 20 })
    {
        litehtml::document::ptr Document = Load(Container, std::string("<!DOCTYPE html><style>body{margin:0}:is(.on){height:30px}</style>"
                                                                       "<div id=a class=") + (Height == 30 ? "on" : "off") + ">a</div>");
        EXPECT("#a", 0, 0, 1000, Height);
    }
}

static void
Styles(const litehtml::element::ptr &Element, std::string &Text)
{
    litehtml::position Box = Element->get_placement();
    char Line[200];

    snprintf(Line, sizeof(Line), "%s %g,%g,%g,%g", Element->get_tagName(), (double)Box.x, (double)Box.y, (double)Box.width,
             (double)Box.height);
    Text += Line;
    for (const auto &Entry : Element->dump_get_attrs())
        Text += ";" + std::get<0>(Entry) + "=" + std::get<1>(Entry);
    Text += "\n";
    for (const auto &Child : Element->children())
        Styles(Child, Text);
}

/* Remembered matches give the same styles as matching every element, which is what adding elements later does */
static void
TestSameStyles(void)
{
    static const char *const Parts[] = {
        "div", "p", ".a", ".b", ".c", ".d", "#i", "#j", "[data-x]", "[data-x=\"1\"]", "[data-x^=\"2\"]", "[class~=a]", "*",
        "p.a", ".a.b", ".c:first-child", ".a:last-child", "p:nth-child(2n+1)", ":is(.b)", ":where(.c)", ":is(.a,#i)",
        ":not(.a)", ":not([data-x])", "div:empty", ".b:has(.c)", ".d:has(+p)", "p:only-child", "div:is(.d)",
    };
    static const char *const Joins[] = { " ", ">", "+", "~", " " };
    static const char *const Attributes[] = { "", " data-x=1", " data-x=22", " data-x", " data-y=1", " id=i", " id=j" };
    unsigned Seed = 12345;
    auto Random = [&Seed](unsigned Limit)
    {
        Seed = Seed * 1103515245 + 12345;
        return (Seed >> 16) % Limit;
    };

    for (int Sheet = 0; Sheet < 10; Sheet++)
    {
        std::string Rules;
        SheetStore Store;
        StoreContainer Kept(Store, 1000);
        std::vector<std::string> Nodes(60);
        std::vector<int> Ups(Nodes.size());

        for (int Rule = 0; Rule < 60; Rule++)
        {
            static const char *const Names[] = { "margin-left", "height", "width", "padding-top" };
            std::string Selector = Parts[Random(std::size(Parts))];

            for (unsigned Left = Random(3); Left > 0; Left--)
                Selector += std::string(Joins[Random(std::size(Joins))]) + Parts[Random(std::size(Parts))];
            if (Random(8) == 0)
                Selector += "::before{content:'x'}" + Selector + "::before";
            Rules += Selector + "{" + Names[Random(std::size(Names))] + ":" + std::to_string(Random(90)) + "px}\n";
            if (Random(10) == 0)
                Rules += "@media (max-width:" + std::to_string(500 + Random(1000)) + "px){.a " + Parts[Random(std::size(Parts))] +
                         "{height:7px}}\n";
        }
        auto Change = [&](size_t Index)
        {
            std::string Classes;

            for (const char *Name : { "a", "b", "c", "d", "e" })
                if (Random(4) == 0)
                    Classes += std::string(" ") + Name;
            Nodes[Index] = " class='" + Classes + "'" + Attributes[Random(std::size(Attributes))];
        };
        for (size_t Index = 0; Index < Nodes.size(); Index++)
        {
            Change(Index);
            Ups[Index] = (int)Random(4);
        }
        for (int Round = 0; Round < 12; Round++)
        {
            std::string Head = "<!DOCTYPE html><style>" + Rules + "</style><body>", Page = "<main>", Expected, Found;
            int Depth = 0;

            for (size_t Index = 0; Index < Nodes.size(); Index++)
            {
                for (int Up = Ups[Index]; Up > 1 && Depth > 0; Up--, Depth--)
                    Page += "</div>";
                if (Index % 3 == 0)
                    Page += "<p" + Nodes[Index] + ">t</p>";
                else
                    Page += "<div" + Nodes[Index] + ">", Depth++;
            }
            TestContainer Fresh;
            litehtml::document::ptr Plain = Load(Fresh, Head);
            Plain->append_children_from_string(*Find(Plain, "body"), Page.c_str(), false);
            Plain->render(1000);
            Styles(Plain->root(), Expected);
            Styles(Load(Kept, Head + Page)->root(), Found);
            if (Expected != Found)
            {
                printf("sheet %d round %d: the styles differ\n", Sheet, Round);
                Failures++;
                break;
            }
            Change(Random((unsigned)Nodes.size()));
            Ups[Random((unsigned)Ups.size())] = (int)Random(4);
        }
        if (Looks(Store) == 0)
            Fail(__LINE__, "nothing was remembered");
    }
}

/* A style sheet of a few rules, some of them in cascade layers */
static std::string
RandomSheet(unsigned &Seed)
{
    static const char *const Frames[] = { "@layer x{", "@layer y{", "@layer x.y{", "@layer x{@layer{", "@layer{", "@media (max-width:1500px){", "@media (max-width:500px){", "", "", "" };
    static const char *const Selectors[] = { "#a", ".k", "div", "#a.k", "body>div", "#b+div", ":not(.k)", ".k::before" };
    static const char *const Names[] = { "height", "width", "margin-left", "padding-top" };
    std::string Sheet;
    auto Random = [&Seed](size_t Limit) { return (Seed = Seed * 1103515245 + 12345) / 65536 % Limit; };

    if (Random(4) == 0)
        Sheet = Random(2) ? "@layer y,x;" : "@layer z;";
    for (size_t Rules = 1 + Random(4); Rules > 0; Rules--)
    {
        const std::string Frame = Frames[Random(std::size(Frames))];

        Sheet += Frame + Selectors[Random(std::size(Selectors))] + "{content:'x';" + Names[Random(std::size(Names))] + ":" +
                 std::to_string(Random(90)) + "px" + (Random(3) ? "}" : "!important}") + std::string(std::count(Frame.begin(), Frame.end(), '{'), '}');
    }
    return Sheet;
}

/* A style sheet that a page has several times is read once: its layers start with the first copy, its rules with the last */
static void
TestRepeatedSheets(void)
{
#define SHEET(Text) "<style>" Text "</style>"
#define ONE SHEET("@layer x{#a{height:30px;color:testcolor}#b{height:10px!important}}#c{height:40px}")
    static const char Start[] = "<!DOCTYPE html><style>body{margin:0}</style>", Body[] = "<div id=a></div><div id=b></div><div id=c></div>";
    static const struct { const char *Sheet, *Other; int Height; } Unnamed[] =
    {
        { SHEET("@layer{#a{height:30px}}"), SHEET("@layer{#a{height:50px}}"), 30 },
        { SHEET("@layer{#a{height:30px!important}}"), SHEET("@layer{#a{height:50px!important}}"), 30 },
        { SHEET("@layer x{@layer{#a{height:30px}}}"), SHEET("@layer x{@layer{#a{height:50px}}}"), 30 },
        { SHEET("@layer x{@layer y{#a{height:30px}}}"), SHEET("@layer x{@layer z{#a{height:50px}}}"), 50 },
    };
    SheetStore Single, Store;
    StoreContainer First(Single, 1000), Container(Store, 1000);
    litehtml::document::ptr Document = Load(First, std::string(Start) + ONE + Body);
    unsigned Seed = 3;

    Document = Load(Container, std::string(Start) + ONE SHEET("@layer y{#a{height:50px}#b{height:60px!important}}#c{height:70px}") ONE ONE + Body);
    EXPECT("#a", 0, 0, 1000, 50);
    EXPECT("#b", 0, 50, 1000, 10);
    EXPECT("#c", 0, 60, 1000, 40);
    CHECK(Single.Colors > 0);
    CHECK(Store.Colors == Single.Colors);
    for (const auto &Case : Unnamed)
    {
        TestContainer Other;
        Document = Load(Other, std::string(Start) + Case.Sheet + Case.Other + Case.Sheet + Body);
        EXPECT("#a", 0, 0, 1000, Case.Height);
        Document.reset();
    }
#undef ONE
#undef SHEET
    for (int Round = 0; Round < 50; Round++)
    {
        const std::string Sheets[] = { RandomSheet(Seed), RandomSheet(Seed), RandomSheet(Seed) };
        std::string Same = "<!DOCTYPE html>", Apart = Same, Found, Expected;
        TestContainer One, Two;

        for (int Copy = 0; Copy < 7; Copy++)
        {
            const std::string &Sheet = Sheets[(Seed = Seed * 1103515245 + 12345) / 65536 % 3];
            Same += "<style>" + Sheet + "</style>";
            Apart += "<style>" + Sheet + "/*" + std::to_string(Copy) + "*/</style>";
        }
        for (std::string *Page : { &Same, &Apart })
            *Page += "<div id=a class=k>a</div><div id=b>b<div class=k>c</div></div><div>d</div>";
        Styles(Load(One, Same)->root(), Found);
        Styles(Load(Two, Apart)->root(), Expected);
        if (Found != Expected)
        {
            printf("%s\n", Same.c_str());
            Fail(__LINE__, "a repeated style sheet has other styles than its copies");
            break;
        }
    }
}

/* When a new page has other style sheets than the last one, only the sheets that the last one did not have are read */
static void
TestChangedSheets(void)
{
#define COLOR ";color:testcolor}"
    static const std::map<char, std::pair<const char *, int>> Sheets =
    {
        { 'a', { "#a{height:30px" COLOR, 30 } },
        { 'b', { "#a{height:40px" COLOR, 40 } },
        { 'c', { "#a{height:50px" COLOR, 50 } },
        { 'm', { "@media (max-width:1500px){#a{height:60px" COLOR "}", 60 } },
        { 'l', { "@layer x{#a{height:70px" COLOR "}", 0 } },
        { 'k', { "@layer y{#a{height:80px" COLOR "}", 0 } },
    };
#undef COLOR
    static const struct { const char *Page; int Read; } Pages[] =
    {
        { "a", 1 }, { "abc", 2 }, { "cabc", 1 }, { "mabc", 1 }, { "mac", 0 }, { "macb", 1 }, { "cb", 0 }, { "bc", 1 }, { "am", 2 },
        { "lakb", 4 }, { "clakb", 1 }, { "clamkb", 1 }, { "clamk", 0 }, { "lakbm", 2 }, { "akbm", 4 },
    };
    SheetStore Store;
    StoreContainer Container(Store, 1000);
    litehtml::document::ptr Document;
    unsigned Seed = 11;
    int Before = 0, Single = 0;
    auto Random = [&Seed](size_t Limit) { return (Seed = Seed * 1103515245 + 12345) / 65536 % Limit; };

    for (const auto &Page : Pages)
    {
        std::string Html = "<!DOCTYPE html><style>body{margin:0}</style>";
        int Height = 0;

        for (const char *Name = Page.Page; *Name; Name++)
        {
            Html += std::string("<style>") + Sheets.at(*Name).first + "</style>";
            Height = Sheets.at(*Name).second ? Sheets.at(*Name).second : Height;
        }
        Document = Load(Container, Html + "<div id=a></div>");
        EXPECT("#a", 0, 0, 1000, Height);
        Single = Single ? Single : Store.Colors;
        if (Single == 0 || Store.Colors - Before != Page.Read * Single)
        {
            printf("%s: %d color values were read, not %d\n", Page.Page, Store.Colors - Before, Page.Read * Single);
            Failures++;
        }
        Before = Store.Colors;
    }

    for (int Height : { 80, 70, 80 })
    {
        Document = Load(Container, std::string("<!DOCTYPE html><style>body{margin:0}</style><style>") +
                                   (Height == 70 ? "@layer y,x;" : "") + "</style><style>" + Sheets.at('l').first +
                                   "</style><style>" + Sheets.at('k').first + "</style><div id=a></div>");
        EXPECT("#a", 0, 0, 1000, Height);
    }

    for (int Round = 0; Round < 10; Round++)
    {
        SheetStore Kept, Apart;
        std::vector<std::string> List = { RandomSheet(Seed), RandomSheet(Seed), RandomSheet(Seed) };
        std::unique_ptr<StoreContainer> LastContainer;
        litehtml::document::ptr Last;
        std::string LastHtml;

        for (int Step = 0; Step < 15; Step++)
        {
            std::unique_ptr<StoreContainer> Now(new StoreContainer(Kept, 1000));
            std::string Html = "<!DOCTYPE html>", Found, Expected;
            TestContainer Fresh;

            for (const std::string &Sheet : List)
                Html += "<style>" + Sheet + "</style>";
            Html += "<div id=a class=k>a</div><div id=b>b<div class=k>c</div></div><div>d</div>";
            litehtml::document::ptr Next = Load(*Now, Html);
            Styles(Next->root(), Found);
            Styles(Load(Fresh, Html)->root(), Expected);
            if (Found != Expected)
            {
                printf("round %d step %d: %s\n", Round, Step, Html.c_str());
                Fail(__LINE__, "a page with changed style sheets is not the new one");
                return;
            }
            if (Last)
            {
                StoreContainer Narrow(Apart, 400);

                Found.clear();
                Expected.clear();
                LastContainer->Width = 400;
                Last->media_changed();
                Last->render(1000);
                Styles(Last->root(), Found);
                Apart = SheetStore();
                Styles(Load(Narrow, LastHtml)->root(), Expected);
                if (Found != Expected)
                {
                    printf("round %d step %d: %s\n", Round, Step, LastHtml.c_str());
                    Fail(__LINE__, "the style sheets of a new page changed the last one");
                    return;
                }
            }
            Last = std::move(Next);
            LastContainer = std::move(Now);
            LastHtml = Html;
            for (size_t Changes = 1 + Random(2); Changes > 0; Changes--)
            {
                const size_t Place = Random(List.size() + 1);

                if (Random(3) == 0 && Place < List.size())
                    List.erase(List.begin() + Place);
                else if (Random(2) && Place < List.size())
                    List[Place] = RandomSheet(Seed);
                else
                    List.insert(List.begin() + Place, !List.empty() && Random(3) == 0 ? std::string(List[Random(List.size())]) : RandomSheet(Seed));
            }
        }
    }
}

/* Lists the drawing calls and draws them into a picture in which every call leaves a trace */
class PictureContainer : public TestContainer
{
public:
    static const int Across = 200, Down = 400;
    lntweb::DrawList List{ Across, Down };
    std::vector<std::vector<uint64_t>> Layers{ std::vector<uint64_t>(Across * Down) };
    std::vector<litehtml::transform_matrix> Moves;
    std::vector<float> Shown;

    void Draw(const lntweb::DrawMark &Mark, const litehtml::clipping *Clip, const litehtml::position &Box)
    {
        double Left = (double)Box.left(), Top = (double)Box.top(), Right = (double)Box.right(), Bottom = (double)Box.bottom();

        List.Add(Mark, Clip, Box, 0);
        for (auto Move = Moves.rbegin(); Move != Moves.rend(); ++Move)
        {
            Left = Move->xx * Left + Move->x0;
            Right = Move->xx * Right + Move->x0;
            Top = Move->yy * Top + Move->y0;
            Bottom = Move->yy * Bottom + Move->y0;
        }
        for (; Clip; Clip = Clip->parent())
        {
            if (Clip->transform_depth() == 0 && Clip->clips_x())
            {
                Left = std::max(Left, (double)Clip->pos().left());
                Right = std::min(Right, (double)Clip->pos().right());
            }
            if (Clip->transform_depth() == 0 && Clip->clips_y())
            {
                Top = std::max(Top, (double)Clip->pos().top());
                Bottom = std::min(Bottom, (double)Clip->pos().bottom());
            }
        }
        for (int Row = std::max((int)std::floor(Top), 0); Row < Down && Row < Bottom; Row++)
            for (int Column = std::max((int)std::floor(Left), 0); Column < Across && Column < Right; Column++)
                Blend(Layers.back()[Row * Across + Column], Mark.Value());
    }
    static void Blend(uint64_t &Pixel, uint64_t Value) { Pixel = (lntweb::DrawMark() << Pixel << Value).Value(); }

    void draw_text(litehtml::uint_ptr, const char *Text, const litehtml::draw_text_opt &Options) override
    {
        Draw(lntweb::DrawMark() << 't' << std::string(Text) << Options.color << Options.pos, Options.clip, Options.pos);
    }
    void draw_solid_fill(litehtml::uint_ptr, const litehtml::background_layer &Layer, const litehtml::web_color &Color,
                         const litehtml::clipping *Clip) override
    {
        Draw(lntweb::DrawMark() << 'f' << List.Seen(Layer.border_box, 1) << Color, Clip, Layer.border_box);
    }
    void draw_borders(litehtml::uint_ptr, const litehtml::borders &Borders, const litehtml::position &Box, bool,
                      const litehtml::clipping *Clip) override
    {
        Draw(lntweb::DrawMark() << 'b' << Borders << List.Seen(Box, 9), Clip, Box);
    }
    void push_mask(litehtml::uint_ptr, const std::vector<litehtml::mask_layer> &Masks) override
    {
        lntweb::DrawMark Whole;

        List.BeginGroup(lntweb::DrawMark() << 'k', true);
        for (const auto &Mask : Masks)
        {
            List.Add(lntweb::DrawMark() << 'i' << Mask.source.url << Mask.clip_box, nullptr, Mask.clip_box, 0);
            Whole << Mask.source.url << Mask.clip_box;
        }
        List.EndMask();
        Shown.push_back((float)(Whole.Value() % 65536));
        Layers.emplace_back(Across * Down);
    }
    void pop_mask(litehtml::uint_ptr Hdc) override { pop_opacity(Hdc); }
    void push_opacity(litehtml::uint_ptr, float Opacity) override
    {
        List.BeginGroup(lntweb::DrawMark() << 'o' << Opacity, false);
        Shown.push_back(Opacity);
        Layers.emplace_back(Across * Down);
    }
    void pop_opacity(litehtml::uint_ptr) override
    {
        std::vector<uint64_t> Top = std::move(Layers.back());
        uint64_t Opacity = (lntweb::DrawMark() << Shown.back()).Value();

        List.EndGroup();
        Layers.pop_back();
        Shown.pop_back();
        for (size_t Index = 0; Index < Top.size(); Index++)
            if (Top[Index])
            {
                Blend(Layers.back()[Index], Top[Index]);
                Blend(Layers.back()[Index], Opacity);
            }
    }
    void push_transform(litehtml::uint_ptr, const litehtml::transform_matrix &Matrix) override
    {
        List.BeginTransform(Matrix);
        Moves.push_back(Matrix);
    }
    void pop_transform(litehtml::uint_ptr) override
    {
        List.EndTransform();
        Moves.pop_back();
    }
};

/* Whatever looks different after a change lies in the part of the window that is drawn again */
/* Writes down the regions that limit each background, without the color of the page */
class ClipContainer : public TestContainer
{
public:
    std::string Regions;

    void draw_solid_fill(litehtml::uint_ptr, const litehtml::background_layer &, const litehtml::web_color &Color,
                         const litehtml::clipping *Clip) override
    {
        char Text[64];

        snprintf(Text, sizeof(Text), "%s%d:", Regions.empty() ? "" : " ", Color.red);
        Regions += Text;
        for (; Clip; Clip = Clip->parent())
        {
            const litehtml::position &Box = Clip->pos();

            snprintf(Text, sizeof(Text), "[%d,%d %dx%d", (int)Box.x, (int)Box.y, (int)Box.width, (int)Box.height);
            Regions += Text;
            if (const litehtml::clip_outline *Outline = Clip->outline())
            {
                for (const auto &Ring : Outline->rings)
                    for (const litehtml::pointF &Corner : Ring)
                    {
                        snprintf(Text, sizeof(Text), " %g,%g", Corner.x, Corner.y);
                        Regions += Text;
                    }
            }
            Regions += "]";
        }
    }
};

static void
TestClipPath(void)
{
    static const struct
    {
        const char *Style;
        const char *Expected;
    } Cases[] = {
        { "", "1: 2:" },
        { "clip-path: none", "1: 2:" },
        { "clip-path: polygon(0 50%, 100% 0, 100% 100%)", "1:[0,0 80x40 0,20 80,0 80,40] 2:[0,0 80x40 0,20 80,0 80,40]" },
        { "clip-path: polygon(10px 1em, calc(100% - 10px) 0, 50% 30px); margin-left: 5px",
          "1:[15,0 60x30 15,16 75,0 45,30] 2:[15,0 60x30 15,16 75,0 45,30]" },
        { "clip-path: inset(5px 10% 20px)", "1:[8,5 64x15] 2:[8,5 64x15]" },
        { "clip-path: inset(50%)", "1:[40,20 0x0] 2:[40,20 0x0]" },
        { "clip-path: inset(0); overflow: hidden", "1:[0,0 80x40] 2:[0,0 80x40][0,0 80x40]" },
        { "box-sizing: border-box; border: 4px solid; padding: 6px; clip-path: inset(0)", "1:[0,0 80x40] 2:[0,0 80x40]" },
        { "clip-path: inset(1px); clip-path: polygon(0 50%, 100%)", "1:[1,1 78x38] 2:[1,1 78x38]" },
        { "clip-path: circle(0)", "1:[40,20 0x0] 2:[40,20 0x0]" } };

    for (const auto &Case : Cases)
    {
        ClipContainer Container;
        std::string Html = "<!DOCTYPE html><body style='margin: 0'><div style='width: 80px; height: 40px; background: #010000; " +
                           std::string(Case.Style) + "'><p style='margin: 0; height: 9px; background: #020000'></p></div>";
        litehtml::position All(0, 0, 1000, 1000);

        litehtml::document::ptr Document = Load(Container, Html);

        Container.Regions.clear();
        Document->draw(0, 0, 0, &All);
        if (Container.Regions != Case.Expected)
        {
            printf("%s: limited to %s, expected %s\n", Case.Style, Container.Regions.c_str(), Case.Expected);
            Failures++;
        }
    }
}

/* Where the mouse reaches a box with a clip path and its larger content: a row of bits for every 5 pixels.
   The expected values are those of document.elementFromPoint in Chromium 159, except for the box with round
   corners, where that is not exact and they come from the picture. */
static void
CheckReach(TestContainer &Container, const std::string &Before, const std::string &Style, const char *Expected)
{
    std::string Html = "<!DOCTYPE html><body style='margin: 0; padding: 15px 20px; display: flow-root'>" + Before +
                       "<div id='a' style='width: 80px; height: 40px; " + Style +
                       "'><p style='margin: -12px 0 0 -18px; width: 200px; height: 100px'></p></div>";
    litehtml::document::ptr Document = Load(Container, Html);
    std::string Found;

    for (int Row = 0; Row < 14; Row++)
    {
        unsigned Bits = 0;
        char Text[16];

        for (int Column = 0; Column < 24; Column++)
        {
            /* Between the pixels, so that no point lies on an edge */
            float X = Column * 5 + 2.5f, Y = Row * 5 + 1.5f;
            litehtml::element::ptr Hit = Document->root_render()->get_element_by_point(X, Y, X, Y, X, Y, nullptr);
            const char *Tag = Hit ? Hit->get_tagName() : "";

            Bits = Bits * 2 + (!strcmp(Tag, "div") || !strcmp(Tag, "p"));
        }
        snprintf(Text, sizeof(Text), "%s%x", Row ? " " : "", Bits);
        Found += Text;
    }
    if (Found != Expected)
    {
        printf("%s %s: reached at\n  %s, expected\n  %s\n", Before.c_str(), Style.c_str(), Found.c_str(), Expected);
        Failures++;
    }
}

static void
TestClipShapes(void)
{
    static const struct
    {
        const char *Style;
        const char *Expected;
    } Cases[] = {
        { "clip-path: none",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: polygon(0 50%, 100% 0, 100% 100%)",
          "0 70 7f0 7ff0 7fff0 1fff0 1ff0 1f0 10 0 0 0 0 0" },
        { "clip-path: polygon(50% 0, 80% 100%, 0 35%, 100% 35%, 20% 100%)",
          "0 0 1800 3c00 3ffc0 7e00 7e00 c300 10080 0 0 0 0 0" },
        { "clip-path: polygon(evenodd, 50% 0, 80% 100%, 0 35%, 100% 35%, 20% 100%)",
          "0 0 1800 3c00 3c3c0 0 6600 c300 10080 0 0 0 0 0" },
        { "clip-path: circle()",
          "0 3c00 7e00 ff00 ff00 ff00 ff00 7e00 3c00 0 0 0 0 0" },
        { "clip-path: circle(16px)",
          "0 0 3c00 7e00 7e00 7e00 7e00 3c00 0 0 0 0 0 0" },
        { "clip-path: circle(50% at 25% 75%)",
          "0 7e000 1ff800 1ff800 3ffc00 3ffc00 3ffc00 3ffc00 3ffc00 3ffc00 1ff800 ff000 7e000 0" },
        { "clip-path: circle(farthest-side at 20px 10px)",
          "0 fffff0 fffff0 fffff0 fffff0 fffff0 ffffe0 ffffe0 ffffe0 ffffc0 ffff80 ffff00 7ffe00 1ff800" },
        { "clip-path: circle(closest-side at right 30px bottom 15px)",
          "0 0 0 f00 1f80 1f80 1f80 f00 600 0 0 0 0 0" },
        { "clip-path: circle(20px at top)",
          "0 ff00 ff00 7e00 3c00 0 0 0 0 0 0 0 0 0" },
        { "clip-path: circle(20px at bottom right)",
          "0 0 0 0 0 3c 7e ff ff ff ff 7e 3c 0" },
        { "clip-path: ellipse()",
          "0 1ff80 7ffe0 ffff0 ffff0 ffff0 7ffe0 3ffc0 7e00 0 0 0 0 0" },
        { "clip-path: ellipse(30px 25%)",
          "0 0 0 1ff80 3ffc0 3ffc0 7e00 0 0 0 0 0 0 0" },
        { "clip-path: ellipse(closest-side farthest-side at 30% 40%)",
          "0 7f800 ff800 ffc00 ffc00 ff800 7f800 3f000 1c000 0 0 0 0 0" },
        { "clip-path: inset(5px 10% 20px round 9px)",
          "0 0 3ffc0 3ffc0 3ffc0 0 0 0 0 0 0 0 0 0" },
        { "clip-path: inset(0 round 40px 10px / 20px)",
          "0 1ffe0 7fff0 ffff0 ffff0 ffff0 fffe0 7ffc0 7fe00 0 0 0 0 0" },
        { "clip-path: inset(-10px -15px round 100px 0)",
          "0 7fffe ffffc 1ffffc 1ffffc 3ffff8 3ffff0 7fffe0 7fffc0 7fff00 7ffc00 0 0 0" },
        { "clip-path: rect(5px 60px auto 12px round 8px)",
          "0 0 1ff00 3ff00 3ff00 3ff00 3ff00 3ff00 1fe00 0 0 0 0 0" },
        { "clip-path: xywh(10px 20% 60% 30px round 50%)",
          "0 0 7000 1fe00 3ff00 3ff00 3fe00 1fe00 0 0 0 0 0 0" },
        { "clip-path: path(\"M10 10 h50 v20 h-50 z m10 5 v10 h30 v-10 z\")",
          "0 0 0 3ff00 30300 30300 3ff00 0 0 0 0 0 0 0" },
        { "clip-path: path(evenodd, \"M10 10H60V35H10Z M20 15V30H50V15Z\")",
          "0 0 0 3ff00 30300 30300 30300 3ff00 0 0 0 0 0 0" },
        { "clip-path: path(\"M0 20 C0 -10 80 -10 80 20 S 0 60 0 20 Z\")",
          "0 3ffc0 7ffe0 ffff0 ffff0 ffff0 ffff0 7ffe0 3ff80 fe00 0 0 0 0" },
        { "clip-path: path(\"M0,40 Q20,-30 40,20 T80,0 V40z\")",
          "0 1c000 3e010 3e010 7f010 7f030 7f830 ff870 ffcf0 0 0 0 0 0" },
        { "clip-path: path(\"M10 30 A30 15 20 1 1 70 30 L40 38 Z\")",
          "0 0 0 3f800 7fe00 7ff80 3ffc0 7e00 0 0 0 0 0 0" },
        { "clip-path: path(\"M10 30 a30 15 20 0 0 60 0 L40 2 Z\")",
          "0 0 1800 3c00 ff00 1ff80 3ffc0 1ffc0 ffe0 7fc0 f80 0 0 0" },
        { "clip-path: path(\"m40 0a20 20 0 0140 20 20 20 0 01-40 20z\")",
          "0 ff0 ff0 ff0 ff0 ff0 ff0 ff0 ff0 ff0 7e0 0 0 0" },
        { "clip-path: path(\"M5 5L75 5 40 38\")",
          "0 0 3ffc0 1ff80 ff00 7e00 3c00 1800 0 0 0 0 0 0" },
        { "clip-path: shape(from 10% 0, line to 100% 20px, curve to 20px 100% with 90px 50px / 30px 10px, close)",
          "0 30000 3f000 3fe00 1ffe0 1fff0 1e7f0 8000 0 0 0 0 0 0" },
        { "clip-path: shape(evenodd from 0 0, hline to 100%, vline by 30px, line by -50% 10px, smooth to 0 20px with 10px 40px, close)",
          "0 ffff0 ffff0 ffff0 ffff0 ffff0 7fff0 1ff80 3800 0 0 0 0 0" },
        { "clip-path: shape(from 10px 20px, arc to 70px 20px of 30px 15px cw large, line to 50% 100%)",
          "0 0 ff00 1ff80 3ffc0 1ff80 7e00 3c00 0 0 0 0 0 0" },
        { "clip-path: shape(from 10px 20px, arc by 60px 0 of 35px, move to 20px 25px, hline by 40px, vline to 100%, close)",
          "0 0 0 0 0 3ffc0 1c080 7900 100 0 0 0 0 0" },
        { "clip-path: circle(20px) border-box; padding: 10px; border: 5px solid",
          "0 0 0 0 0 0 780 fc0 1fe0 1fe0 1fe0 1fe0 fc0 780" },
        { "clip-path: padding-box inset(0); padding: 10px 4px; border: 10px solid",
          "0 0 0 0 0 3ffff 3ffff 3ffff 3ffff 3ffff 3ffff 3ffff 3ffff 3ffff" },
        { "clip-path: content-box; padding: 10px; border: 5px solid",
          "0 0 0 0 0 0 1fffe 1fffe 1fffe 1fffe 1fffe 1fffe 1fffe 1fffe" },
        { "clip-path: margin-box; margin: 10px",
          "0 0 0 fffff fffff fffff fffff fffff fffff fffff fffff fffff fffff 0" },
        { "clip-path: border-box; border-radius: 30px 8px",
          "0 1fff0 3fff0 7fff0 ffff0 fffe0 fffe0 fffc0 7ff00 0 0 0 0 0" },
        { "clip-path: padding-box; border-radius: 30px; border: 10px solid",
          "0 0 0 0 0 fff0 1fff8 3fffc 3fffc 3fffc 3fffc 1fff8 fff0 0" },
        { "clip-path: circle(0)",
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0" },
        { "clip-path: circle(-5px)",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: polygon(0 0, 10px)",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: path(\"L 10 10\")",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: path(\"M 10 10 L 20,\")",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: ellipse(10px)",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: inset(1px round)",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: circle(10px) circle(20px)",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "clip-path: circle(5px at left 10px)",
          "0 0 180000 180000 0 0 0 0 0 0 0 0 0 0" },
        { "-webkit-clip-path: circle(15px)",
          "0 0 3c00 7e00 7e00 7e00 3c00 1800 0 0 0 0 0 0" },
        { "display: inline-block; clip-path: circle(15px)",
          "0 0 0 0 1800 3c00 7e00 7e00 7e00 3c00 0 0 0 0" },
        { "position: relative; clip-path: ellipse(20px 20px at 0 0)",
          "0 ff0000 ff0000 7e0000 3c0000 0 0 0 0 0 0 0 0 0" } };

    for (const auto &Case : Cases)
    {
        TestContainer Container;

        CheckReach(Container, "", Case.Style, Case.Expected);
    }
}

/* Reads the images as the browser does, without drawing them */
class SvgContainer : public TestContainer
{
public:
    std::vector<std::unique_ptr<lntweb::SvgImage>> Images;

    litehtml::uint_ptr svg_load(const char *Code) override
    {
        Images.push_back(lntweb::SvgImage::Load(Code));
        return (litehtml::uint_ptr)Images.back().get();
    }
    std::shared_ptr<const litehtml::svg_clip> svg_clip_path(litehtml::uint_ptr Id, const std::string &Name,
                                                            const litehtml::size &Box) override
    {
        return ((lntweb::SvgImage *)Id)->ClipPath(Name, Box);
    }
};

/* The same for clip paths that are elements of an SVG image */
static void
TestClipElements(void)
{
    static const struct
    {
        const char *ImageStyle;
        const char *Style;
        const char *Image;
        const char *Expected;
    } Cases[] = {
        /* The names as scripts write the page out */
        { "width:0;height:0;position:absolute", "",
          "<clippath id='c'><circle cx='40' cy='20' r='16'/></clippath>",
          "0 0 3c00 7e00 7e00 7e00 7e00 3c00 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><circle cx='40' cy='20' r='16'/></clipPath>",
          "0 0 3c00 7e00 7e00 7e00 7e00 3c00 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c' clipPathUnits='objectBoundingBox'><circle cx='.5' cy='.5' r='.43'/></clipPath>",
          "0 3c00 1ff80 3ffc0 7ffe0 7ffe0 3ffc0 ff00 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><rect x='4' y='4' width='30' height='20'/><circle cx='52' cy='22' r='16'/></clipPath>",
          "0 0 7e700 7ef80 7ffc0 7ffc0 1f80 f80 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><rect x='4' y='4' width='40' height='30'/><path d='M30 10V39H74V10Z'/></clipPath>",
          "0 0 7f800 7ffe0 7ffe0 7ffe0 7ffe0 7ffe0 3fe0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><path clip-rule='evenodd' d='M4 4H74V37H4Z M19 14V29H59V14Z'/><circle cx='39' cy='21' r='6'/></clipPath>",
          "0 0 7ffe0 7ffe0 718e0 718e0 700e0 7ffe0 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c' transform='translate(20 5) scale(.5)'><rect width='80' height='40'/></clipPath>",
          "0 0 ff00 ff00 ff00 ff00 0 0 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><polygon points='40,0 79,39 1,39' transform='rotate(20 40 20)'/></clipPath>",
          "0 c00 3c00 fe00 3fe00 ffe00 3ff00 ff00 1f80 380 40 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='d'><rect x='0' y='0' width='40' height='40'/></clipPath><clipPath id='c' clip-path='url(#d)'><circle cx='40' cy='20' r='18'/></clipPath>",
          "0 1000 7000 7000 f000 f000 7000 3000 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='d'><rect x='0' y='0' width='40' height='40'/></clipPath><clipPath id='c'><circle cx='40' cy='20' r='18' clip-path='url(#d)'/><rect x='62' y='2' width='14' height='14'/></clipPath>",
          "0 10e0 70e0 70e0 f000 f000 7000 3000 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<defs><ellipse id='e' cx='40' cy='20' rx='30' ry='12'/><clipPath id='c'><use href='#e' x='6'/></clipPath></defs>",
          "0 0 1e00 ffc0 1ffe0 1ffe0 7f80 0 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'></clipPath>",
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><circle cx='40' cy='20' r='16' display='none'/><rect width='24' height='24'/></clipPath>",
          "0 f8000 f8000 f8000 f8000 f8000 0 0 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='x'><circle cx='40' cy='20' r='16'/></clipPath>",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "width:0;height:0;position:absolute", "",
          "<g id='c'><circle cx='40' cy='20' r='16'/></g>",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c' clipPathUnits='objectBoundingBox'><path d='M0 .5L.5 0L1 .5L.5 1Z'/><rect x='.8' y='0' width='.2' height='.3'/></clipPath>",
          "0 1870 7e70 1ff80 7ffe0 7ffe0 1ff80 7e00 1800 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c'><circle cx='40' cy='20' r='16' visibility='hidden'/><rect width='24' height='24'/></clipPath>",
          "0 f8000 f8000 f8000 f8000 f8000 0 0 0 0 0 0 0 0" },
        { "width:0;height:0;position:absolute", "",
          "<clipPath id='c' clip-path='url(#c)'><circle cx='40' cy='20' r='16'/></clipPath>",
          "0 0 3c00 7e00 7e00 7e00 7e00 3c00 0 0 0 0 0 0" },
        { "display:none", "",
          "<clipPath id='c'><circle cx='40' cy='20' r='16'/></clipPath>",
          "0 ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff ffffff" },
        { "width:0;height:0;position:absolute", "padding:10px;border:5px solid",
          "<clipPath id='c'><circle cx='40' cy='20' r='16'/></clipPath>",
          "0 0 0 0 3c00 7e00 7e00 7e00 7e00 3c00 0 0 0 0" },
        { "width:0;height:0;position:absolute", "padding:10px;border:5px solid",
          "<clipPath id='c' clipPathUnits='objectBoundingBox'><circle cx='.5' cy='.5' r='.43'/></clipPath>",
          "0 0 0 0 fc0 7ff8 fffc 1fffe 3ffff 3ffff 3ffff 3ffff 3ffff 1fffe" } };

    for (const auto &Case : Cases)
    {
        SvgContainer Container;

        CheckReach(Container, "<svg style='" + std::string(Case.ImageStyle) + "'>" + Case.Image + "</svg>",
                   std::string(Case.Style) + "; clip-path: url(#c)", Case.Expected);
    }
}

/* A combined outline has a point when one, or when all, of its parts have it */
static void
TestCombinedOutlines(void)
{
    unsigned Seed = 1;
    auto Random = [&Seed](int Range) { Seed = Seed * 1103515245 + 12345; return (int)(Seed >> 16 & 0x7FFF) % Range; };
    int Wrong = 0, Inside = 0;

    for (int Round = 0; Round < 400; Round++)
    {
        std::vector<litehtml::clip_outline> Parts(2 + Random(3));

        for (litehtml::clip_outline &Part : Parts)
        {
            Part.even_odd = Random(2) != 0;
            Part.rings.resize(1 + Random(2));
            for (auto &Ring : Part.rings)
                for (int Corner = 3 + Random(6); Corner > 0; Corner--)
                    Ring.emplace_back((float)Random(40), (float)Random(40));
        }
        for (bool All : { false, true })
        {
            litehtml::clip_outline Whole = litehtml::combine_outlines(Parts, All);

            for (int Point = 0; Point < 200; Point++)
            {
                float X = Random(40) + 0.37f, Y = Random(40) + 0.59f;
                size_t Count = 0;

                for (const litehtml::clip_outline &Part : Parts)
                    Count += Part.contains(X, Y);
                bool Expected = All ? Count == Parts.size() : Count > 0;
                Inside += Expected;
                Wrong += Whole.contains(X, Y) != Expected;
            }
        }
    }
    /* A point within rounding of an edge may fall on either side */
    if (Wrong > 4 || Inside < 10000)
    {
        printf("combined outlines: %d points of 160000 are wrong, %d are inside\n", Wrong, Inside);
        Failures++;
    }
}

/* Gives elements the state that the page writer marked, as the browser does */
class StateContainer : public ClipContainer
{
public:
    bool Inside = false;
    bool keeps_document_source() const override { return true; }
    SheetStore Store;

    std::shared_ptr<const litehtml::parsed_stylesheets> get_parsed_stylesheets() { return Store.Kept; }
    void keep_parsed_stylesheets(const std::shared_ptr<const litehtml::parsed_stylesheets> &Parsed) { Store.Kept = Parsed; }
    std::shared_ptr<litehtml::selector_matches> exchange_selector_matches(const std::shared_ptr<litehtml::selector_matches> &Matches)
    {
        return std::exchange(Store.Matches, Matches);
    }
    litehtml::element::ptr create_element(const char *Name, const litehtml::string_map &Attributes,
                                          const std::shared_ptr<litehtml::document> &Document) override
    {
        const char *State = Inside ? nullptr : lntweb::MarkedState(Attributes);
        litehtml::element::ptr Element;

        if (!State)
            return nullptr;
        Inside = true;
        Element = Document->create_element(Name, Attributes);
        Inside = false;
        Element->set_pseudo_class(litehtml::_id(State), true);
        return Element;
    }
};

static void
TestTopLayer(void)
{
    /* the popup is in a small box that cuts off its content, under a box with a high z-index */
    static const char Page[] = "<!DOCTYPE html><style>body{margin:0}#m{margin:0;padding:0;border:0;width:50px;height:20px;background:#030000;left:70px;top:90px;right:auto;bottom:auto}"
                               "#m:popover-open{height:30px}#m:not(:popover-open){display:none}</style>"
                               "<div style='position:relative;overflow:hidden;width:40px;height:10px;margin:60px 0 0 60px;z-index:1;color:#040000'>"
                               "<p id=m style='%s' data-lnt-box=%s><b style='background:currentColor;display:block;height:5px'></b></p></div>"
                               "<div style='position:absolute;z-index:9;left:0;top:0;width:300px;height:300px;background:#050000'></div>";
    static const struct
    {
        const char *Style, *State, *Expected;
        int Y, Height;
    } Cases[] = { { "", "closed", "5:", 0, 0 },
                  { "", "popover", "5: 3: 0:[70,90 50x30]", 90, 30 },
                  { "position:absolute", "popover", "5: 3: 0:[70,90 50x30]", 90, 30 },
                  { "position:relative", "popover", "5: 3: 0:[70,90 50x30]", 90, 30 },
                  { "position:absolute;z-index:-1", "popover", "5: 3: 0:[70,90 50x30]", 90, 30 } };

    for (const auto &Case : Cases)
    {
        StateContainer Container;
        char Html[2048];
        litehtml::position All(0, 0, 1000, 1000);

        snprintf(Html, sizeof(Html), Page, Case.Style, Case.State);
        litehtml::document::ptr Document = Load(Container, Html);
        /* a page is only changed in place when its style sheets were kept from the page before */
        Document = Load(Container, Html);
        Container.Regions.clear();
        Document->draw(0, 0, 0, &All);
        if (Container.Regions != Case.Expected)
        {
            printf("popup %s %s: drew %s, expected %s\n", Case.State, Case.Style, Container.Regions.c_str(), Case.Expected);
            Failures++;
        }
        if (Case.Height)
            EXPECT("#m", 70, Case.Y, 50, Case.Height);
        /* the same popup, opened and closed in the page that is shown */
        for (const char *State : { "closed", Case.State, "closed" })
        {
            snprintf(Html, sizeof(Html), Page, Case.Style, State);
            bool Changed = Document->update_from_string(Html);
            Document->render(1000);
            Container.Regions.clear();
            Document->draw(0, 0, 0, &All);
            if (!Changed || Container.Regions != (strcmp(State, "closed") ? Case.Expected : Cases[0].Expected))
            {
                printf("popup %s %s, changed in place %d: drew %s\n", State, Case.Style, Changed, Container.Regions.c_str());
                Failures++;
            }
        }
    }
}

/* A tooltip as github.com makes it, with the rules that a shadow tree has for its host */
static void
TestTooltip(void)
{
    static const char Html[] =
        "<!DOCTYPE html><html><head><style>:where(x-tip){--top:var(--at-top,0);--left:var(--at-left,0);padding:var(--pad) 8px !important;background:#060000 !important;"
        "border:0 !important;opacity:0;width:max-content !important;inset:var(--top) auto auto var(--left) !important;overflow:visible !important}"
        ":where(x-tip):where(:is(.n,.s)){--top:calc(var(--at-top,0) + var(--offset,0.25rem));--left:var(--at-left)}"
        ":where(x-tip):after{position:absolute;display:block;left:0;right:0;height:4px;content:''}:where(x-tip):where(.s):after{bottom:100%}"
        "@keyframes in{from{opacity:0}to{opacity:1}}:where(x-tip):where(:popover-open),:where(x-tip):where(:popover-open):before{animation-name:in;animation-fill-mode:forwards}"
        "</style><style>:root{--pad:4px}body{margin:0}.pa{position:absolute !important}</style></head><body><p>a <x-tip popover=manual data-lnt-box=popover class='pa s' "
        "style='--at-top:90px;--at-left:70px'><b style='display:block;width:30px;height:10px'></b></x-tip></p></body></html>";
    StateContainer Container;
    litehtml::document::ptr Document = Load(Container, Html);
    litehtml::position All(0, 0, 1000, 1000);

    EXPECT("x-tip", 78, 98, 30, 10);
    Container.Opacities.clear();
    Container.Regions.clear();
    Document->draw(0, 0, 0, &All);
    if (Container.Regions != "6:" || !Container.Opacities.empty())
    {
        printf("tooltip: drew %s with %d opacities\n", Container.Regions.c_str(), (int)Container.Opacities.size());
        Failures++;
    }
}

static void
TestSupportedSelectors(void)
{
    static const struct
    {
        const char *Condition;
        int Width;
    } Cases[] = { { "selector(:popover-open)", 20 }, { "not selector(:popover-open)", 10 }, { "selector(a > .b:has(i))", 20 },
                  { "selector(:no-such-state)", 10 }, { "not selector(:no-such-state)", 20 }, { "selector(a, b)", 10 },
                  { "no-such-test(a)", 10 }, { "selector(:modal) and (display: block)", 20 } };

    for (const auto &Case : Cases)
    {
        TestContainer Container;
        litehtml::document::ptr Document = Load(Container, std::string("<!DOCTYPE html><style>#a{width:10px}@supports ") + Case.Condition +
                                                               "{#a{width:20px}}</style><div id=a>a</div>");

        if ((int)Document->root()->select_one("#a")->get_placement().width != Case.Width)
        {
            printf("@supports %s: expected %d\n", Case.Condition, Case.Width);
            Failures++;
        }
    }
}

static void
TestHeldAnimations(void)
{
    static const struct
    {
        const char *Css;
        float Expected;
    } Cases[] = { { "#a{opacity:0;animation:in 1s forwards}@keyframes in{from{opacity:0}to{opacity:.5}}", 0.5f },
                  { "@keyframes in{0%{opacity:0}50%,100%{opacity:.5}}#a{opacity:0;animation-name:in;animation-fill-mode:both}", 0.5f },
                  { "#a{opacity:.2;animation:in 1s}@keyframes in{to{opacity:.5}}", 0.2f },
                  { "#a{opacity:.2;animation:in 1s infinite both}@keyframes in{to{opacity:.5}}", 0.2f },
                  { "#a{opacity:.2;animation:none 1s forwards}@keyframes in{to{opacity:.5}}", 0.2f } };

    for (const auto &Case : Cases)
    {
        TestContainer Container;
        litehtml::document::ptr Document = Load(Container, std::string("<!DOCTYPE html><style>") + Case.Css + "</style><div id=a>a</div>");
        float Opacity = Document->root()->select_one("#a")->css().get_opacity();

        if (std::fabs(Opacity - Case.Expected) > 0.001f)
        {
            printf("%s: opacity %g, expected %g\n", Case.Css, Opacity, Case.Expected);
            Failures++;
        }
    }
}

static void
TestDrawnAgain(void)
{
    static const char *const Styles[] =
    {
        "background:red", "background:blue", "border:2px solid green", "opacity:.5", "opacity:.7", "margin-top:7px",
        "transform:translate(9px,4px)", "transform:scale(1.5)", "transform:scale(1.5,3)", "position:absolute;left:90px;top:60px", "color:red",
        "position:relative;z-index:-1;left:5px", "visibility:hidden", "display:none", "width:60px;overflow:hidden", "margin-top:90px",
        "mask-image:url(a.png)", "mask-image:url(b.png)", "height:9px;overflow:hidden", "",
    };
    const size_t Count = sizeof(Styles) / sizeof(Styles[0]), Boxes = 16;
    litehtml::position Clip(0, 0, PictureContainer::Across, PictureContainer::Down);
    std::unique_ptr<PictureContainer> Before;
    std::vector<size_t> Style(Boxes, Count - 1);
    unsigned Seed = 7, Different = 0, Partly = 0, Missed = 0, Idle = 0;
    auto Random = [&Seed](size_t Limit) { return (Seed = Seed * 1103515245 + 12345) / 65536 % Limit; };

    for (int Step = 0; Step < 600; Step++)
    {
        std::unique_ptr<PictureContainer> After(new PictureContainer);
        std::string Html = "<!DOCTYPE html><style>html{background:white}body{margin:0;border:1px solid blue}div{width:50px}</style>";
        lntweb::DrawArea Area;

        if (Step % 5)
            Style[Random(Boxes)] = Random(Count);
        for (size_t Box = 0; Box < Boxes; Box++)
            Html += std::string("<div style='") + Styles[Style[Box]] + "'>b" + (Box % 3 == 1 ? "<div>i</div>" : "") + (Box % 4 ? "</div>" : "");
        {
            litehtml::document::ptr Document = Load(*After, Html);
            Document->draw(0, 0, 0, &Clip);
        }
        if (Before)
        {
            const std::vector<uint64_t> &Old = Before->Layers[0], &New = After->Layers[0];
            bool Changed = lntweb::DrawList::Changed(Before->List, After->List, Area);

            for (int Index = 0; Index < (int)New.size(); Index++)
            {
                int X = Index % After->Across, Y = Index / After->Across;
                bool Again = Changed && X >= Area.Left && X < Area.Right && Y >= Area.Top && Y < Area.Bottom;

                Missed += Old[Index] != New[Index] && !Again;
            }
            Different += Old != New;
            Partly += Changed && (Area.Right - Area.Left) * (Area.Bottom - Area.Top) < After->Across * After->Down / 2;
            Idle += Changed && !(Step % 5);
        }
        Before = std::move(After);
    }
    printf("%u of 600 steps look different, %u draw less than half of the window\n", Different, Partly);
    CHECK(Missed == 0);
    CHECK(Idle == 0);
    CHECK(Different > 200 && Partly > 150);
}

class LivePicture : public PictureContainer
{
public:
    SheetStore &Store;

    explicit LivePicture(SheetStore &Shared) : Store(Shared) {}
    bool keeps_document_source() const override { return true; }
    std::shared_ptr<const litehtml::parsed_stylesheets> get_parsed_stylesheets() override { return Store.Kept; }
    void keep_parsed_stylesheets(const std::shared_ptr<const litehtml::parsed_stylesheets> &Parsed) override { Store.Kept = Parsed; }
    std::shared_ptr<litehtml::selector_matches> exchange_selector_matches(const std::shared_ptr<litehtml::selector_matches> &Matches) override
    {
        return std::exchange(Store.Matches, Matches);
    }
};

class TreeText : public litehtml::dumper
{
public:
    std::string Text;

    void begin_node(const std::string &Name) override { Text += "\n<" + Name; }
    void end_node() override { Text += ">"; }
    void begin_attrs_group(const std::string &Name) override { Text += " " + Name; }
    void end_attrs_group() override {}
    void add_attr(const std::string &Name, const std::string &Value) override { Text += " " + Name + "=" + Value; }
};

static std::string
Describe(LivePicture &Container, const litehtml::document::ptr &Document)
{
    litehtml::position Clip(0, 0, PictureContainer::Across, PictureContainer::Down);
    std::string Boxes;
    TreeText Tree;

    Document->render(PictureContainer::Across);
    Container.List = lntweb::DrawList(PictureContainer::Across, PictureContainer::Down);
    Container.Layers.assign(1, std::vector<uint64_t>(PictureContainer::Across * PictureContainer::Down));
    Container.Shown.clear();
    Document->draw(0, 0, 0, &Clip);
    Document->dump(Tree);
    std::function<void(const litehtml::element::ptr &)> Add = [&](const litehtml::element::ptr &Element)
    {
        litehtml::position Place = Element->get_placement();
        std::string Text;

        if (Element->is_text())
            Element->get_text(Text);
        Boxes += std::string("\n") + Element->get_tagName() + " " + Text;
        for (litehtml::pixel_t Value : { Place.x, Place.y, Place.width, Place.height, Element->css().get_font_size() })
            Boxes += " " + std::to_string(Value.value());
        for (const auto &Child : Element->children())
            Add(Child);
        Boxes += ";";
    };
    Add(Document->root());
    return Boxes + Tree.Text;
}

/* A box in columns keeps its place when its layout is used again */
static void
TestColumnsAgain(void)
{
    static const char Style[] =
        "<!DOCTYPE html><style>body{margin:0}i{display:inline-block;width:30px;height:20px;vertical-align:top}"
        ".m{columns:2;column-gap:10px;width:70px;line-height:0}.r{overflow:hidden}</style>";
    static const char Columns[] = "<div class=m><div class=r><i></i><i></i><i></i><i></i></div></div>";
    static const char *const Around[][2] =
    {
        { "", "" },
        { "<div style='display:flex;width:50%;position:absolute'>", "</div>" },
        { "<div style='display:grid;align-items:start'><div>", "</div></div>" },
        { "<div style='display:inline-flex;flex-direction:column'><div style='display:flex'>", "</div></div>" },
    };

    for (const auto &Pair : Around)
    {
        PictureContainer Container;
        litehtml::document::ptr Document = Load(Container, std::string(Style) + Pair[0] + Columns + Pair[1]);
        std::string Places;

        for (const litehtml::element::ptr &Element : Document->root()->select_all("i"))
        {
            litehtml::position Place = Element->get_placement();

            Places += std::to_string(int(Place.x)) + "," + std::to_string(int(Place.y)) + " ";
        }
        if (Places != "0,0 0,20 40,0 40,20 ")
            printf("columns in '%s': %s\n", Pair[0], Places.c_str());
        CHECK(Places == "0,0 0,20 40,0 40,20 ");
    }
}

class CountedPicture : public PictureContainer
{
public:
    unsigned Asked = 0;

    void get_image_size(litehtml::uint_ptr Image, litehtml::size &Size) override
    {
        Asked++;
        PictureContainer::get_image_size(Image, Size);
    }
};

/* Boxes inside of each other are not laid out again for a size that changes nothing */
static void
TestNestedLayouts(void)
{
    static const char *const Boxes[] = { "display:flex", "display:flex;flex-direction:column", "display:grid" };

    for (const char *Box : Boxes)
    {
        unsigned Asked[2];

        for (int Deep = 0; Deep < 2; Deep++)
        {
            CountedPicture Container;
            std::string Html = "<!DOCTYPE html><body>";

            for (int Level = 0; Level < (Deep ? 12 : 6); Level++)
                Html += std::string("<div style='") + Box + "'><p>" + std::to_string(Level) + "</p><div>";
            litehtml::document::ptr Document = Load(Container, Html + "<img src=a>");
            Asked[Deep] = Container.Asked;
        }
        printf("%s: the size of a picture was read %u and %u times\n", Box, Asked[0], Asked[1]);
        CHECK(Asked[0] > 0 && Asked[1] <= 3 * Asked[0]);
    }
}

/* A document that is changed in place is the same as one that is created from the new text */
static void
TestLiveDocument(void)
{
    static const char Sheet[] =
        "<style>body{margin:0}p{margin:2px}.a{color:red}.b{padding:3px}.a+.b{margin-left:9px}.a~p{border:1px solid blue}"
        "li:first-child{color:green}li:last-child{font-size:20px}:empty{height:4px}div:nth-child(2n){background:red}"
        ".c::before{content:'x'}.c+.c::after{content:open-quote 'y'}.b .c{width:40px}.a .b span{font-size:9px}"
        "p:only-child{background:blue}.a+div label i{color:red}#n3{height:11px}p:not(.a):first-child{width:50px}%s</style>";
    static const char *const More[] = { "", "div:has(.a){border:2px solid green}", "li{counter-increment:n}li::before{content:counter(n)}" };
    static const char *const Tags[] = { "div", "p", "span", "ul", "li", "label", "x-box", "table", "button", "h1", "i" };
    static const char *const Classes[] = { "", " class=a", " class=b", " class='a b'", " class=c", " style='width:30px;color:blue'", " id=n3", " hidden" };
    struct Node { std::string Tag, Attributes, Text; std::vector<Node> Children; };
    unsigned Seed = 11, Live = 0, Kept = 0;
    auto Random = [&Seed](size_t Limit) { return (Seed = Seed * 1103515245 + 12345) / 65536 % Limit; };
    std::function<Node(int)> Make = [&](int Depth)
    {
        Node Result{ Tags[Random(11)], Classes[Random(8)], Random(3) ? "word " + std::to_string(Random(5)) : "", {} };

        for (size_t Count = Depth < 4 ? Random(4) : 0; Count > 0; Count--)
            Result.Children.push_back(Make(Depth + 1));
        return Result;
    };
    std::function<std::string(const Node &)> Write = [&](const Node &From)
    {
        bool Table = From.Tag == "table";
        std::string Result = "<" + From.Tag + From.Attributes + ">" + (Table ? "<tr><td>" : "") + From.Text;

        for (const Node &Child : From.Children)
            Result += Write(Child);
        return Result + (Table ? "</td></tr>" : "") + "</" + From.Tag + ">";
    };
    std::function<Node &(Node &)> Pick = [&](Node &From) -> Node & {
        return From.Children.empty() || !Random(4) ? From : Pick(From.Children[Random(From.Children.size())]);
    };

    for (int Round = 0; Round < 60; Round++)
    {
        SheetStore Store;
        char Style[2048];
        Node Body{ "body", "", "", { Make(0), Make(0), Make(0), Make(0) } };
        std::unique_ptr<LivePicture> Container(new LivePicture(Store));
        litehtml::document::ptr Document;

        snprintf(Style, sizeof(Style), Sheet, More[Round % 3]);
        for (int Step = 0; Step < 25; Step++)
        {
            std::string Html = std::string("<!DOCTYPE html><title>t</title>") + Style + Write(Body);
            LivePicture Fresh(Store);
            litehtml::document::ptr Expected = Load(Fresh, Html);
            litehtml::element::ptr Before = Document ? Document->root()->children().back() : nullptr;

            if (Document && Document->update_from_string(Html))
            {
                Live++;
                Document->render(1000);
                Kept += Document->root()->children().back() == Before;
            }
            else
            {
                Document.reset();
                Container.reset(new LivePicture(Store));
                Document = Load(*Container, Html);
            }
            std::string New = Describe(*Container, Document), Right = Describe(Fresh, Expected);
            if (New != Right || Container->Layers[0] != Fresh.Layers[0])
            {
                size_t At = std::mismatch(New.begin(), New.begin() + std::min(New.size(), Right.size()), Right.begin()).first - New.begin();

                printf("round %d step %d differs at %s\ninstead of %s\nin %s\n", Round, Step, New.substr(At < 90 ? 0 : At - 90, 180).c_str(),
                       Right.substr(At < 90 ? 0 : At - 90, 180).c_str(), Html.substr(Html.find("</style>")).c_str());
                Fail(__LINE__, "the changed document is not the new one");
                return;
            }
            Node &Place = Pick(Body);
            switch (Random(6))
            {
                case 0: Place.Text = "text " + std::to_string(Random(9)); break;
                case 1: Place.Attributes = Classes[Random(8)]; break;
                case 2: Place.Children.insert(Place.Children.begin() + Random(Place.Children.size() + 1), Make(2)); break;
                case 3: if (!Place.Children.empty()) Place.Children.erase(Place.Children.begin() + Random(Place.Children.size())); break;
                case 4: if (Place.Children.size() > 1) std::swap(Place.Children.front(), Place.Children.back()); break;
            }
        }
    }
    static const char *const Pairs[][3] =
    {
        { "div:has(.a){height:50px}", "<div><p><i>1</i></p></div>", "<div><p><i class=a>1</i></p></div>" },
        { ".a+div label i{font-size:30px}", "<p>1</p><div><label><i>2</i></label></div>", "<p class=a>1</p><div><label><i>2</i></label></div>" },
        { "p:empty{height:50px}", "<p>1</p>2", "<p></p>2" },
        { "p:last-child{height:50px}", "<p>1</p>", "<p>1</p><p>2</p>" },
    };
    for (const auto &Pair : Pairs)
    {
        SheetStore Store;
        LivePicture Changed(Store), Fresh(Store);
        std::string Start = std::string("<!DOCTYPE html><style>") + Pair[0] + "</style><body>";
        litehtml::document::ptr Document = Load(Changed, Start + Pair[1]), Expected = Load(Fresh, Start + Pair[2]);
        std::string Old = Describe(Changed, Document);

        CHECK(Document->update_from_string(Start + Pair[2]));
        Document->render(1000);
        std::string New = Describe(Changed, Document);
        CHECK(New == Describe(Fresh, Expected));
        CHECK(New != Old);
    }
    printf("%u of 1440 documents were changed in place, %u kept their body\n", Live, Kept);
    CHECK(Live > 700 && Kept > 600);
}

class AheadPicture : public LivePicture
{
public:
    std::string Log;

    using LivePicture::LivePicture;
    void import_css_ahead(const std::vector<std::string> &Urls, const std::string &Base) override
    {
        Log += "ahead on '" + Base + "':";
        for (const auto &Url : Urls)
            Log += ' ' + Url;
        Log += '|';
    }
    void import_css(std::string &Text, const std::string &Url, std::string &) override
    {
        Log += Url + '|';
        Text = "p{color:red}";
    }
};

static void
TestSheetsAhead()
{
    static const char *const Pages[][2] =
    {
        { "<link rel=stylesheet href=one><link rel=icon href=icon><link rel=stylesheet data-href=none><link rel=stylesheet href=''>"
          "<style>p{margin:0}</style><body><div><link rel=stylesheet href=two media=print></div><template><link rel=stylesheet href=no></template>",
          "ahead on '': one two|one|two|" },
        { "<base target=_top><base href=/dir/><base href=/other/><link rel=stylesheet href=one>", "ahead on '/dir/': one|one|" },
        { "<link rel=icon href=icon><style>p{margin:0}</style><p>Text", "" },
    };

    for (const auto &Page : Pages)
    {
        SheetStore Store;
        AheadPicture Picture(Store);
        litehtml::document::ptr Document = Load(Picture, std::string("<!DOCTYPE html>") + Page[0]);

        if (Picture.Log != Page[1])
            printf("sheets were loaded as %s\n", Picture.Log.c_str());
        CHECK(Picture.Log == Page[1]);
    }
}

class SheetPicture : public LivePicture
{
public:
    std::vector<std::string> &Loaded;

    SheetPicture(SheetStore &Shared, std::vector<std::string> &Names) : LivePicture(Shared), Loaded(Names) {}
    void import_css(std::string &Text, const std::string &Name, std::string &) override
    {
        static const std::map<std::string, std::string> Sheets =
        {
            { "nothing", ".unused{color:testcolor}" },
            { "red", "p{color:red;margin:1px}.a{padding:2px}" },
            { "blue", "p{color:blue}.a{padding:5px}#n3{height:9px}" },
            { "near", ".a+p{height:30px}.b>.c{width:70px}p:first-child{border:1px solid red}" },
            { "has", "div:has(.c){border:3px solid green}" },
            { "media", "@media (min-width:500px){.b{height:33px}}@media (max-width:500px){.b{height:44px}}" },
            { "before", ".c::before{content:'z'}.b::after{content:'q'}" },
            { "variable", ".a{--w:60px}.c{width:var(--w,20px)}" },
            { "root", "html{color:green}" },
            { "layer", "@layer one{p{color:green!important}}" },
            { "import", "@import 'red';.a{color:green}" },
            { "selection", ".b::selection{color:red}" },
            { "face", ".unused{color:red}@FONT-face{font-family:Test;src:url(x.woff2)}" },
        };
        auto Found = Sheets.find(Name);

        Loaded.push_back(Name);
        Text = Found == Sheets.end() ? "" : Found->second;
    }
    std::string resolve_color(const std::string &Name) const override
    {
        Store.Colors += Name == "testcolor";
        return Name == "testcolor" ? "#123456" : "";
    }
};

/* Style sheets that come and go in a changed document */
static void
TestLiveSheets(void)
{
    static const char *const Names[] = { "nothing", "red", "blue", "near", "has", "media", "before", "variable", "root", "layer", "import", "selection", "missing" };
    static const char *const Parts[] = { "<p>1</p>", "<p class=a>2</p>", "<div class=b><i class=c>3</i><p>4</p></div>", "<div><p id=n3>5</p></div>", "<p class='a b'>6</p>", "<x-box class=a>7<y-box>8</y-box></x-box>" };
    static const char Start[] = "<!DOCTYPE html><html><head><style>@layer x{p{margin:7px}}body{margin:0}p{height:12px}</style>";
    std::vector<std::string> Loaded;
    unsigned Seed = 5, Live = 0, Grown = 0;
    auto Random = [&Seed](size_t Limit) { return (Seed = Seed * 1103515245 + 12345) / 65536 % Limit; };

    {
        SheetStore Store;
        std::unique_ptr<SheetPicture> First(new SheetPicture(Store, Loaded)), Second(new SheetPicture(Store, Loaded));
        const std::string Base = std::string(Start) + "<style>i{color:testcolor}</style>", Body = "</head><body><div><p class=a>1</p></div><i>2</i><link rel=stylesheet href=blue>";
        litehtml::document::ptr Document = Load(*First, Base + Body), Other = Load(*Second, Base + Body);
        litehtml::element::ptr Kept = Document->root()->select_one("i"), Paragraph = Document->root()->select_one("p");
        int Colors = Store.Colors;

        CHECK(Document->update_from_string(Base + "<link rel=stylesheet href=nothing data-loading=1>" + Body));
        CHECK(Document->root()->select_one("i") == Kept);
        CHECK(Document->root()->select_one("p") == Paragraph);
        CHECK(Store.Colors == Colors + 1);
        CHECK(Document->update_from_string(Base + "<link rel=stylesheet href=nothing>" + Body));
        CHECK(Document->root()->select_one("i") == Kept);
        CHECK(Other->update_from_string(Base + "<link rel=stylesheet href=nothing>" + Body));
        CHECK(Store.Colors == Colors + 1);
        CHECK(Document->update_from_string(Base + "<link rel=stylesheet href=nothing><link rel=stylesheet href=red>" + Body));
        CHECK(Document->root()->select_one("i") == Kept);
        CHECK(Document->root()->select_one("p") != Paragraph);
        CHECK(Document->root()->select_one("p")->css().get_color() == litehtml::web_color(0, 0, 255));
        CHECK(Store.Colors == Colors + 1);
        Kept = Document->root()->select_one("i");
        CHECK(Document->update_from_string(Base + "<link rel=stylesheet href=nothing><link rel=stylesheet href=red><style></style><style>.no{color:red}</style>" + Body));
        CHECK(Document->root()->select_one("i") == Kept);
    }
    for (const char *Name : { "nothing", "red" })
    {
        SheetStore Store;
        SheetPicture Changed(Store, Loaded), Fresh(Store, Loaded);
        const std::string After = std::string(Start) + "<link rel=stylesheet href=" + Name + "></head><body><p>1</p><x-box class=a>2</x-box>";
        litehtml::document::ptr Document = Load(Changed, std::string(Start) + "</head><body><p>1</p>"), Expected = Load(Fresh, After);

        CHECK(Document->update_from_string(After));
        CHECK(Describe(Changed, Document) == Describe(Fresh, Expected));
    }
    for (const char *Sheet : { "<link rel=stylesheet href=face>", "<style>@font-face{font-family:Test;src:url(x.woff2)}</style>" })
    {
        SheetStore Store;
        SheetPicture First(Store, Loaded), Second(Store, Loaded), Third(Store, Loaded);
        const std::string Body = "</head><body><p>1</p>";
        litehtml::document::ptr Document = Load(First, Start + Body), Other = Load(Second, Start + Body);

        CHECK(!Document->update_from_string(std::string(Start) + Sheet + Body));
        Document = Load(Third, std::string(Start) + Sheet + Body);
        CHECK(!Other->update_from_string(std::string(Start) + Sheet + Body));
    }
    for (int Round = 0; Round < 60; Round++)
    {
        SheetStore Store, Apart;
        std::vector<std::string> Head, Body = { Parts[0], Parts[1], Parts[2] };
        std::unique_ptr<SheetPicture> Container(new SheetPicture(Store, Loaded));
        litehtml::document::ptr Document;

        for (int Step = 0; Step < 20; Step++)
        {
            std::string Html = Start;

            for (const std::string &Part : Head)
                Html += Part;
            Html += "</head><body>";
            for (const std::string &Part : Body)
                Html += Part;
            SheetPicture Fresh(Round % 2 ? Store : Apart, Loaded);
            litehtml::document::ptr Expected = Load(Fresh, Html);
            if (Document && Document->update_from_string(Html))
            {
                Live++;
                Document->render(1000);
            }
            else
            {
                Document.reset();
                Container.reset(new SheetPicture(Store, Loaded));
                Document = Load(*Container, Html);
            }
            std::string New = Describe(*Container, Document), Right = Describe(Fresh, Expected);
            if (New != Right || Container->Layers[0] != Fresh.Layers[0])
            {
                printf("round %d step %d: %s\n", Round, Step, Html.c_str());
                Fail(__LINE__, "the document with other style sheets is not the new one");
                return;
            }
            std::vector<std::string> &Place = Random(3) ? Head : Body;
            std::string Link = std::string("<link rel=stylesheet href=") + Names[Random(Random(3) ? 8 : 13)] + (Random(4) ? "" : " media='(max-width:500px)'") + ">";
            if (!Random(4))
                Link = std::string("<style>") + (Random(3) ? "p{color:green}.b{padding:1px}" : "") + "</style>";
            switch (Random(6))
            {
                case 0: Body.insert(Body.begin() + Random(Body.size() + 1), Parts[Random(6)]); break;
                case 1: if (!Place.empty()) Place.erase(Place.begin() + Random(Place.size())); break;
                case 2: if (!Place.empty() && Place.back()[1] == 'l') Place.back().insert(5, " data-x=" + std::to_string(Random(3))); break;
                default: Grown++; Place.insert(Place.begin() + Random(Place.size() + 1), Link); break;
            }
        }
    }
    printf("%u of 1140 documents were changed in place, %u got a style sheet\n", Live, Grown);
    CHECK(Live > 600);
}

/* Attributes of the root element that no rule looks at do not need a new document */
static void
TestLiveRoot(void)
{
    static const struct { const char *Before, *After; bool Live; } Cases[] =
    {
        { "", " data-loaded aria-describedby=tip", true },
        { " data-loaded aria-describedby=tip lang=en", " lang=en aria-label=x", true },
        { " data-loaded=1", " data-loaded=2", true },
        { "", " data-named", false },
        { "", " data-inside", false },
        { " data-parent=1", " data-parent=2", false },
        { "", " data-has", false },
        { "", " aria-busy=true", false },
        { "", " class=a", false },
        { "", " style='color:red'", false },
        { " lang=en", " lang=de", false },
        { " data-loaded", " data-loaded id=n", false },
    };
    static const char Rest[] = "><head><style>[data-named]{color:red}:not(:is(p,[data-inside])) b{color:blue}[data-parent='2']>body p{color:green}"
                               "div:has([data-has]){color:red}html[aria-busy] p{color:red}.a p{color:red}</style></head><body><p>1</p><b>2</b>";

    for (const auto &Case : Cases)
    {
        SheetStore Store;
        LivePicture Changed(Store), Fresh(Store);
        std::string Before = std::string("<!DOCTYPE html><html") + Case.Before + Rest, After = std::string("<!DOCTYPE html><html") + Case.After + Rest;
        litehtml::document::ptr Document = Load(Changed, Before), Expected = Load(Fresh, After);
        litehtml::element::ptr Kept = Document->root()->select_one("p");

        if (Document->update_from_string(After) != Case.Live)
        {
            printf("'%s' to '%s'\n", Case.Before, Case.After);
            Fail(__LINE__, "a changed root element was not treated as expected");
        }
        if (!Case.Live)
            continue;
        Document->render(1000);
        CHECK(Document->root()->select_one("p") == Kept);
        CHECK(Describe(Changed, Document) == Describe(Fresh, Expected));
        for (const char *Name : { "data-loaded", "aria-describedby", "aria-label", "lang" })
        {
            const char *Old = Document->root()->get_attr(Name, "-"), *New = Expected->root()->get_attr(Name, "-");
            CHECK(!strcmp(Old, New));
        }
        CHECK(Document->update_from_string(After + "<p>3</p>"));
    }
}

int
main(int argc, char **argv)
{
    if (argc > 1)
    {
        TestContainer Container;
        std::ifstream File(argv[1], std::ios::binary);
        litehtml::document::ptr Document =
            Load(Container, std::string(std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>()));
        if (Document)
        {
            litehtml::position Clip = {0, 0, 1000, 600};
            Dump(Document->root(), 0);
            Document->draw(0, 0, 0, &Clip);
            printf("%s\n", Container.Fills.c_str());
        }
        return 0;
    }
    TestCenter();
    TestPercentColumns();
    TestInlineBlocks();
    TestNoScript();
    TestOpacity();
    TestCalculatedColors();
    TestPrefixedMask();
    TestClearFields();
    TestGenericFaces();
    TestLineBoxes();
    TestTextBoxes();
    TestWheel();
    TestWheelNesting();
    TestBoxPositions();
    TestVisiblePart();
    TestBodyScroll();
    TestScrollAreas();
    TestMovedBoxes();
    TestKeys();
    TestButtonFrame();
    TestPlainFields();
    TestColorBehind();
    TestDialogs();
    TestStyleMedia();
    TestSharedSheets();
    TestGeneratedOnce();
    TestGeneratedContent();
    TestGeneratedRules();
    TestLaidOutOnce();
    TestClipPath();
    TestClipShapes();
    TestClipElements();
    TestCombinedOutlines();
    TestTopLayer();
    TestTooltip();
    TestHeldAnimations();
    TestSupportedSelectors();
    TestDrawnAgain();
    TestColumnsAgain();
    TestNestedLayouts();
    TestLiveDocument();
    TestSheetsAhead();
    TestLiveSheets();
    TestLiveRoot();
    TestMatchesOnce();
    TestSameStyles();
    TestRepeatedSheets();
    TestChangedSheets();
    printf("lntweb.layout: %d failures\n", Failures);
    return Failures ? 1 : 0;
}
