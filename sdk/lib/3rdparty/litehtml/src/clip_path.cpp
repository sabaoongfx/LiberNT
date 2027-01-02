#include "clip_path.h"
#include "css_parser.h"
#include "gradient.h"
#include "html.h"
#include "style.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace litehtml
{
    namespace
    {
        // The largest distance between a curve and the lines that replace it, in pixels
        constexpr double flat_enough = 0.02;
        constexpr double far_away    = 1e6;
        constexpr double pi_value    = 3.14159265358979323846;

        // ------------------------------------------------------------------ parsing

        class token_reader
        {
            const css_token_vector& m_tokens;
            size_t                  m_index = 0;

          public:
            explicit token_reader(const css_token_vector& tokens) :
                m_tokens(tokens)
            {
            }
            bool done() const
            {
                return m_index >= m_tokens.size();
            }
            size_t place() const
            {
                return m_index;
            }
            void back_to(size_t place)
            {
                m_index = place;
            }
            bool word(const char* name)
            {
                if(done() || m_tokens[m_index].ident() != name)
                {
                    return false;
                }
                m_index++;
                return true;
            }
            bool sign(char ch)
            {
                if(done() || m_tokens[m_index].ch != ch)
                {
                    return false;
                }
                m_index++;
                return true;
            }
            bool length(css_length& out, int options = f_length_percentage)
            {
                css_length value;
                if(done() || !value.from_token(m_tokens[m_index], options))
                {
                    return false;
                }
                out = value;
                m_index++;
                return true;
            }
            bool angle(float& out)
            {
                if(done() || !parse_angle(m_tokens[m_index], out))
                {
                    return false;
                }
                m_index++;
                return true;
            }
        };

        bool read_pair(token_reader& in, clip_point& out)
        {
            return in.length(out.x) && in.length(out.y);
        }

        void set_percent(css_length& length, bool& far, float percent)
        {
            length.set_value(percent, css_units_percentage);
            far = false;
        }

        // left | right (or x-start | x-end), with an offset if wanted
        bool read_side(token_reader& in, bool horizontal, bool with_offset, css_length& length, bool& far)
        {
            const bool near_side = in.word(horizontal ? "left" : "top");
            if(!near_side && !in.word(horizontal ? "right" : "bottom"))
            {
                return false;
            }
            if(with_offset)
            {
                far = !near_side;
                return in.length(length);
            }
            set_percent(length, far, near_side ? 0.0f : 100.0f);
            return true;
        }

        // https://drafts.csswg.org/css-values-4/#position
        bool read_position(token_reader& in, clip_point& out)
        {
            const size_t start = in.place();
            // Two sides, each with an offset
            for(const bool x_first : {true, false})
            {
                clip_point point;
                in.back_to(start);
                if(x_first ? read_side(in, true, true, point.x, point.far_x) && read_side(in, false, true, point.y, point.far_y)
                           : read_side(in, false, true, point.y, point.far_y) && read_side(in, true, true, point.x, point.far_x))
                {
                    out = point;
                    return true;
                }
            }
            // A column and a row. Only two keywords may change places.
            {
                clip_point point;
                in.back_to(start);
                auto read = [&](bool horizontal, bool& keyword) {
                    css_length& length = horizontal ? point.x : point.y;
                    bool&       far    = horizontal ? point.far_x : point.far_y;
                    keyword            = true;
                    if(in.word("center"))
                    {
                        set_percent(length, far, 50.0f);
                        return true;
                    }
                    if(read_side(in, horizontal, false, length, far))
                    {
                        return true;
                    }
                    keyword = false;
                    return in.length(length);
                };
                bool first = false, second = false;
                if(read(true, first) && read(false, second))
                {
                    out = point;
                    return true;
                }
                in.back_to(start);
                if(read(false, first) && read(true, second) && first && second)
                {
                    out = point;
                    return true;
                }
                // One value; the other one is the center.
                for(const bool horizontal : {true, false})
                {
                    in.back_to(start);
                    point = clip_point();
                    if(read(horizontal, first) && (horizontal || first))
                    {
                        set_percent(horizontal ? point.y : point.x, horizontal ? point.far_y : point.far_x, 50.0f);
                        out = point;
                        return true;
                    }
                }
            }
            in.back_to(start);
            return false;
        }

        // 1 to 4 radii, in the order of the corners from the top left one
        bool read_radii(token_reader& in, css_length (&out)[4])
        {
            int count = 0;
            while(count < 4 && in.length(out[count], f_length_percentage | f_positive))
            {
                count++;
            }
            if(count == 0)
            {
                return false;
            }
            if(count < 2)
            {
                out[1] = out[0];
            }
            if(count < 3)
            {
                out[2] = out[0];
            }
            if(count < 4)
            {
                out[3] = out[1];
            }
            return true;
        }

        // [ round <'border-radius'> ]?
        bool read_round(token_reader& in, clip_shape& out)
        {
            if(!in.word("round"))
            {
                return true;
            }
            css_length x[4], y[4];
            if(!read_radii(in, x))
            {
                return false;
            }
            if(in.sign('/'))
            {
                if(!read_radii(in, y))
                {
                    return false;
                }
            } else
            {
                std::copy(std::begin(x), std::end(x), std::begin(y));
            }
            out.rounded               = true;
            out.radius.top_left_x     = x[0];
            out.radius.top_left_y     = y[0];
            out.radius.top_right_x    = x[1];
            out.radius.top_right_y    = y[1];
            out.radius.bottom_right_x = x[2];
            out.radius.bottom_right_y = y[2];
            out.radius.bottom_left_x  = x[3];
            out.radius.bottom_left_y  = y[3];
            return true;
        }

        bool read_extent(token_reader& in, css_length& length, clip_extent& extent)
        {
            static const struct
            {
                const char* name;
                clip_extent extent;
            } names[] = {
                {"closest-side",    clip_extent_closest_side   },
                {"farthest-side",   clip_extent_farthest_side  },
                {"closest-corner",  clip_extent_closest_corner },
                {"farthest-corner", clip_extent_farthest_corner},
            };
            for(const auto& item : names)
            {
                if(in.word(item.name))
                {
                    extent = item.extent;
                    return true;
                }
            }
            if(in.length(length, f_length_percentage | f_positive))
            {
                extent = clip_extent_length;
                return true;
            }
            return false;
        }

        bool is_corner(clip_extent extent)
        {
            return extent == clip_extent_closest_corner || extent == clip_extent_farthest_corner;
        }

        bool read_round_shape(token_reader& in, bool circle, clip_shape& out)
        {
            out.type = circle ? clip_shape_circle : clip_shape_ellipse;
            set_percent(out.center.x, out.center.far_x, 50.0f);
            set_percent(out.center.y, out.center.far_y, 50.0f);
            if(read_extent(in, out.lengths[0], out.extent[0]))
            {
                out.extent[1] = out.extent[0];
                if(!circle && !read_extent(in, out.lengths[1], out.extent[1]))
                {
                    // Only a keyword can stand for both axes.
                    if(out.extent[0] == clip_extent_length)
                    {
                        return false;
                    }
                } else if(!circle && (is_corner(out.extent[0]) || is_corner(out.extent[1])))
                {
                    return false;
                }
            }
            return !in.word("at") || read_position(in, out.center);
        }

        // [ nonzero | evenodd ]?
        bool read_fill_rule(token_reader& in, clip_shape& out)
        {
            out.even_odd = in.word("evenodd");
            return out.even_odd || in.word("nonzero");
        }

        bool read_polygon(const css_token_vector& args, clip_shape& out)
        {
            out.type   = clip_shape_path;
            bool first = true;
            for(const auto& item : parse_comma_separated_list(args))
            {
                token_reader in(item);
                if(first && read_fill_rule(in, out))
                {
                    if(!in.done())
                    {
                        return false;
                    }
                    first = false;
                    continue;
                }
                first = false;
                clip_command command;
                command.type = out.commands.empty() ? 'M' : 'L';
                if(!read_pair(in, command.end) || !in.done())
                {
                    return false;
                }
                out.commands.push_back(command);
            }
            return !out.commands.empty();
        }

        // [ <position> | <length-percentage>{2} [ from [ start | end | origin ] ]? ]
        bool read_control(token_reader& in, const clip_command& command, clip_point& point, clip_anchor& anchor)
        {
            anchor             = command.relative ? clip_anchor_start : clip_anchor_origin;
            const size_t start = in.place();
            if(read_pair(in, point))
            {
                if(in.word("from"))
                {
                    if(in.word("start"))
                    {
                        anchor = clip_anchor_start;
                    } else if(in.word("end"))
                    {
                        anchor = clip_anchor_end;
                    } else if(in.word("origin"))
                    {
                        anchor = clip_anchor_origin;
                    } else
                    {
                        return false;
                    }
                }
                return true;
            }
            in.back_to(start);
            point = clip_point();
            return !command.relative && read_position(in, point);
        }

        bool read_arc_options(token_reader& in, clip_command& command)
        {
            bool has_radius = false, has_sweep = false, has_size = false, has_angle = false;
            while(!in.done())
            {
                if(!has_radius && in.word("of"))
                {
                    has_radius = true;
                    if(!in.length(command.control[0].x))
                    {
                        return false;
                    }
                    if(!in.length(command.control[0].y))
                    {
                        command.control[0].y = command.control[0].x;
                        command.one_radius   = true;
                    }
                } else if(!has_sweep && in.word("cw"))
                {
                    has_sweep = command.clockwise = true;
                } else if(!has_sweep && in.word("ccw"))
                {
                    has_sweep = true;
                } else if(!has_size && in.word("large"))
                {
                    has_size = command.large = true;
                } else if(!has_size && in.word("small"))
                {
                    has_size = true;
                } else if(!has_angle && in.word("rotate"))
                {
                    has_angle = true;
                    if(!in.angle(command.angle))
                    {
                        return false;
                    }
                } else
                {
                    return false;
                }
            }
            return has_radius;
        }

        bool read_shape_command(token_reader& in, clip_command& command)
        {
            static const struct
            {
                const char* name;
                char        type;
            } names[] = {
                {"move",   'M'},
                {"line",   'L'},
                {"hline",  'H'},
                {"vline",  'V'},
                {"curve",  'C'},
                {"smooth", 'S'},
                {"arc",    'A'},
            };
            if(in.word("close"))
            {
                command.type = 'Z';
                return in.done();
            }
            const auto* item = std::find_if(std::begin(names), std::end(names), [&](const auto& name) { return in.word(name.name); });
            if(item == std::end(names))
            {
                return false;
            }
            command.type     = item->type;
            command.relative = in.word("by");
            if(!command.relative && !in.word("to"))
            {
                return false;
            }
            if(command.type == 'H' || command.type == 'V')
            {
                const bool  horizontal = command.type == 'H';
                css_length& length     = horizontal ? command.end.x : command.end.y;
                bool&       far        = horizontal ? command.end.far_x : command.end.far_y;
                if(!in.length(length))
                {
                    if(command.relative)
                    {
                        return false;
                    }
                    if(in.word("center"))
                    {
                        set_percent(length, far, 50.0f);
                    } else if(!read_side(in, horizontal, false, length, far))
                    {
                        return false;
                    }
                }
                return in.done();
            }
            if(command.relative ? !read_pair(in, command.end) : !read_position(in, command.end))
            {
                return false;
            }
            if(command.type == 'A')
            {
                return read_arc_options(in, command);
            }
            if(command.type == 'C')
            {
                if(!in.word("with") || !read_control(in, command, command.control[0], command.anchor[0]))
                {
                    return false;
                }
                if(!in.sign('/'))
                {
                    command.type = 'Q';
                } else if(!read_control(in, command, command.control[1], command.anchor[1]))
                {
                    return false;
                }
            } else if(command.type == 'S')
            {
                if(!in.word("with"))
                {
                    command.type = 'T';
                } else if(!read_control(in, command, command.control[1], command.anchor[1]))
                {
                    return false;
                }
            }
            return in.done();
        }

        // https://drafts.csswg.org/css-shapes-2/#shape-function
        bool read_shape(const css_token_vector& args, clip_shape& out)
        {
            out.type        = clip_shape_path;
            const auto list = parse_comma_separated_list(args);
            if(list.size() < 2)
            {
                return false;
            }
            for(size_t index = 0; index < list.size(); index++)
            {
                token_reader in(list[index]);
                clip_command command;
                if(index == 0)
                {
                    read_fill_rule(in, out);
                    command.type = 'M';
                    if(!in.word("from") || !read_position(in, command.end) || !in.done())
                    {
                        return false;
                    }
                } else if(!read_shape_command(in, command))
                {
                    return false;
                }
                out.commands.push_back(command);
            }
            return true;
        }

        // Reads the numbers of SVG path data: https://www.w3.org/TR/SVG2/paths.html#PathDataBNF
        class path_reader
        {
            const char* m_now;
            const char* m_end;

            static bool is_digit(char ch)
            {
                return ch >= '0' && ch <= '9';
            }
            char peek(size_t ahead = 0) const
            {
                return ahead < static_cast<size_t>(m_end - m_now) ? m_now[ahead] : '\0';
            }

          public:
            explicit path_reader(const std::string& text) :
                m_now(text.data()),
                m_end(text.data() + text.size())
            {
            }
            void skip_space()
            {
                while(m_now < m_end && (*m_now == ' ' || (*m_now >= '\t' && *m_now <= '\r' && *m_now != '\v')))
                {
                    m_now++;
                }
            }
            bool done()
            {
                skip_space();
                return m_now == m_end;
            }
            bool letter(char& out)
            {
                skip_space();
                const char ch = peek();
                if(!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')))
                {
                    return false;
                }
                out = ch;
                m_now++;
                return true;
            }
            bool comma()
            {
                skip_space();
                if(peek() != ',')
                {
                    return false;
                }
                m_now++;
                skip_space();
                return true;
            }
            bool number(double& out)
            {
                skip_space();
                size_t     size = 0;
                const bool sign = peek() == '+' || peek() == '-';
                size += sign;
                double value = 0, scale = 1;
                bool   digits = false;
                for(; is_digit(peek(size)); size++)
                {
                    value  = value * 10 + (peek(size) - '0');
                    digits = true;
                }
                if(peek(size) == '.' && (digits || is_digit(peek(size + 1))))
                {
                    for(size++; is_digit(peek(size)); size++)
                    {
                        scale  /= 10;
                        value  += (peek(size) - '0') * scale;
                        digits  = true;
                    }
                }
                if(!digits)
                {
                    return false;
                }
                if(peek(size) == 'e' || peek(size) == 'E')
                {
                    size_t     at       = size + 1;
                    const bool negative = peek(at) == '-';
                    at += peek(at) == '+' || peek(at) == '-';
                    if(is_digit(peek(at)))
                    {
                        int power = 0;
                        for(; is_digit(peek(at)); at++)
                        {
                            power = std::min(power * 10 + (peek(at) - '0'), 400);
                        }
                        value *= std::pow(10.0, negative ? -power : power);
                        size   = at;
                    }
                }
                out    = std::isfinite(value) ? std::min(value, far_away) : far_away;
                out    = peek() == '-' ? -out : out;
                m_now += size;
                return true;
            }
            bool flag(bool& out)
            {
                skip_space();
                if(peek() != '0' && peek() != '1')
                {
                    return false;
                }
                out = *m_now++ == '1';
                return true;
            }
        };

        bool read_path_data(const std::string& text, std::vector<clip_command>& out)
        {
            path_reader in(text);
            while(!in.done())
            {
                char letter = 0;
                if(!in.letter(letter))
                {
                    return false;
                }
                const bool relative = letter >= 'a';
                char       type     = relative ? static_cast<char>(letter - 'a' + 'A') : letter;
                if(out.empty() && type != 'M')
                {
                    return false;
                }
                if(type == 'Z')
                {
                    out.emplace_back();
                    continue;
                }
                bool again = false;
                do
                {
                    clip_command command;
                    command.type      = type;
                    command.relative  = relative;
                    command.anchor[0] = command.anchor[1] = relative ? clip_anchor_start : clip_anchor_origin;
                    bool started = false;
                    auto next    = [&](css_length& length) {
                        double value = 0;
                        if(started)
                        {
                            in.comma();
                        }
                        started = true;
                        if(!in.number(value))
                        {
                            return false;
                        }
                        length = css_length(static_cast<float>(value));
                        return true;
                    };
                    auto pair = [&](clip_point& point) { return next(point.x) && next(point.y); };
                    auto flag = [&](bool& value) {
                        in.comma();
                        return in.flag(value);
                    };
                    css_length angle;
                    bool       good = false;
                    switch(type)
                    {
                    case 'M':
                    case 'L':
                    case 'T':
                        good = pair(command.end);
                        break;
                    case 'H':
                        good = next(command.end.x);
                        break;
                    case 'V':
                        good = next(command.end.y);
                        break;
                    case 'C':
                        good = pair(command.control[0]) && pair(command.control[1]) && pair(command.end);
                        break;
                    case 'S':
                        good = pair(command.control[1]) && pair(command.end);
                        break;
                    case 'Q':
                        good = pair(command.control[0]) && pair(command.end);
                        break;
                    case 'A':
                        good = pair(command.control[0]) && next(angle) && flag(command.large) &&
                               flag(command.clockwise) && pair(command.end);
                        command.angle = angle.val();
                        break;
                    default:
                        break;
                    }
                    if(!good)
                    {
                        return false;
                    }
                    out.push_back(command);
                    if(type == 'M')
                    {
                        type = 'L';
                    }
                    // More numbers repeat the command.
                    const bool comma = in.comma();
                    path_reader look = in;
                    double      unused;
                    again = look.number(unused);
                    if(comma && !again)
                    {
                        return false;
                    }
                } while(again);
            }
            return !out.empty();
        }

        bool read_path(const css_token_vector& args, clip_shape& out)
        {
            out.type   = clip_shape_path;
            auto list  = parse_comma_separated_list(args);
            if(list.size() == 2)
            {
                token_reader in(list[0]);
                if(!read_fill_rule(in, out) || !in.done())
                {
                    return false;
                }
                list.erase(list.begin());
            }
            return list.size() == 1 && list[0].size() == 1 && list[0][0].type == STRING &&
                   read_path_data(list[0][0].str(), out.commands);
        }

        bool read_function(const css_token& token, clip_shape& out)
        {
            const auto   name = lowcase(token.name());
            const auto&  args = token.value;
            token_reader in(args);
            if(name == "polygon")
            {
                return read_polygon(args, out);
            }
            if(name == "path")
            {
                return read_path(args, out);
            }
            if(name == "shape")
            {
                return read_shape(args, out);
            }
            if(name == "circle" || name == "ellipse")
            {
                return read_round_shape(in, name == "circle", out) && in.done();
            }
            if(name == "inset")
            {
                out.type  = clip_shape_inset;
                int count = 0;
                while(count < 4 && in.length(out.lengths[count]))
                {
                    count++;
                }
                if(count == 0)
                {
                    return false;
                }
                if(count < 2)
                {
                    out.lengths[1] = out.lengths[0];
                }
                if(count < 3)
                {
                    out.lengths[2] = out.lengths[0];
                }
                if(count < 4)
                {
                    out.lengths[3] = out.lengths[1];
                }
                return read_round(in, out) && in.done();
            }
            if(name == "rect")
            {
                out.type = clip_shape_rect;
                for(int index = 0; index < 4; index++)
                {
                    if(in.word("auto"))
                    {
                        // The edges are top, right, bottom and left.
                        out.lengths[index].set_value(index == 1 || index == 2 ? 100.0f : 0.0f, css_units_percentage);
                    } else if(!in.length(out.lengths[index]))
                    {
                        return false;
                    }
                }
                return read_round(in, out) && in.done();
            }
            if(name == "xywh")
            {
                out.type = clip_shape_xywh;
                for(int index = 0; index < 4; index++)
                {
                    if(!in.length(out.lengths[index], index < 2 ? f_length_percentage : f_length_percentage | f_positive))
                    {
                        return false;
                    }
                }
                return read_round(in, out) && in.done();
            }
            return false;
        }

        // ------------------------------------------------------------------ geometry

        struct spot
        {
            double x = 0;
            double y = 0;
        };

        double tame(double value)
        {
            return std::isfinite(value) ? std::clamp(value, -far_away, far_away) : 0.0;
        }

        double number_of(pixel_t value)
        {
            return static_cast<double>(value.value());
        }

        // Turns curves into short lines
        class outline_writer
        {
            clip_outline m_outline;
            spot         m_start, m_now;
            bool         m_open = false;

          public:
            const spot& now() const
            {
                return m_now;
            }
            void move(spot to)
            {
                m_start = m_now = to;
                m_open          = false;
            }
            void line(spot to)
            {
                if(!m_open)
                {
                    m_outline.rings.emplace_back();
                    m_outline.rings.back().emplace_back(static_cast<float>(tame(m_now.x)), static_cast<float>(tame(m_now.y)));
                    m_start = m_now;
                    m_open  = true;
                }
                m_outline.rings.back().emplace_back(static_cast<float>(tame(to.x)), static_cast<float>(tame(to.y)));
                m_now = to;
            }
            void close()
            {
                m_now  = m_start;
                m_open = false;
            }
            void cubic(spot one, spot two, spot to)
            {
                const spot   from = m_now;
                const double bend = std::max(std::hypot(from.x - 2 * one.x + two.x, from.y - 2 * one.y + two.y),
                                             std::hypot(one.x - 2 * two.x + to.x, one.y - 2 * two.y + to.y));
                const int    count = steps(std::sqrt(0.75 * tame(bend) / flat_enough));
                for(int index = 1; index < count; index++)
                {
                    const double t = static_cast<double>(index) / count, u = 1 - t;
                    const double a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
                    line({a * from.x + b * one.x + c * two.x + d * to.x, a * from.y + b * one.y + c * two.y + d * to.y});
                }
                line(to);
            }
            // A part of an ellipse, without the point that it starts from
            void ellipse(spot center, double rx, double ry, double tilt, double from, double sweep, spot to)
            {
                const double radius = std::max(rx, ry);
                const double step   = radius > flat_enough ? 2 * std::acos(1 - flat_enough / radius) : pi_value;
                const int    count  = steps(std::fabs(sweep) / step);
                for(int index = 1; index < count; index++)
                {
                    const double angle = from + sweep * index / count;
                    const double x = rx * std::cos(angle), y = ry * std::sin(angle);
                    line({center.x + x * std::cos(tilt) - y * std::sin(tilt), center.y + x * std::sin(tilt) + y * std::cos(tilt)});
                }
                line(to);
            }
            // https://www.w3.org/TR/SVG2/implnote.html#ArcImplementationNotes
            void arc(double rx, double ry, double tilt, bool large, bool clockwise, spot to)
            {
                const spot from = m_now;
                rx              = std::fabs(rx);
                ry              = std::fabs(ry);
                if(from.x == to.x && from.y == to.y)
                {
                    return;
                }
                if(rx < 1e-6 || ry < 1e-6)
                {
                    line(to);
                    return;
                }
                const double c = std::cos(tilt), s = std::sin(tilt);
                const double hx = (from.x - to.x) / 2, hy = (from.y - to.y) / 2;
                const double x = c * hx + s * hy, y = c * hy - s * hx;
                // Radii that are too small for the distance grow.
                const double need = (x * x) / (rx * rx) + (y * y) / (ry * ry);
                if(need > 1)
                {
                    rx *= std::sqrt(need);
                    ry *= std::sqrt(need);
                }
                const double below = rx * rx * y * y + ry * ry * x * x;
                const double left  = std::max(0.0, (rx * rx * ry * ry - below) / below);
                const double side  = (large == clockwise ? -1 : 1) * std::sqrt(left);
                const double mx = side * rx * y / ry, my = -side * ry * x / rx;
                const spot   center = {c * mx - s * my + (from.x + to.x) / 2, s * mx + c * my + (from.y + to.y) / 2};
                const double first  = std::atan2((y - my) / ry, (x - mx) / rx);
                double       sweep  = std::atan2((-y - my) / ry, (-x - mx) / rx) - first;
                if(clockwise && sweep < 0)
                {
                    sweep += 2 * pi_value;
                } else if(!clockwise && sweep > 0)
                {
                    sweep -= 2 * pi_value;
                }
                ellipse(center, rx, ry, tilt, first, sweep, to);
            }
            static int steps(double wanted)
            {
                return std::isfinite(wanted) ? static_cast<int>(std::clamp(std::ceil(wanted), 1.0, 500.0)) : 1;
            }
            clipping finish(bool even_odd, const clipping* parent, int transform_depth)
            {
                m_outline.even_odd = even_odd;
                return make_outline_clipping(std::move(m_outline), parent, transform_depth);
            }
        };

        clipping resolve_box(double x, double y, double width, double height, const border_radiuses* corners,
                             const clipping* parent, int transform_depth)
        {
            width  = std::max(0.0, width);
            height = std::max(0.0, height);
            double rx[4] = {}, ry[4] = {};
            bool   round = false;
            if(corners)
            {
                const pixel_t all_x[4] = {corners->top_left_x, corners->top_right_x, corners->bottom_right_x, corners->bottom_left_x};
                const pixel_t all_y[4] = {corners->top_left_y, corners->top_right_y, corners->bottom_right_y, corners->bottom_left_y};
                for(int index = 0; index < 4; index++)
                {
                    rx[index] = number_of(all_x[index]);
                    ry[index] = number_of(all_y[index]);
                    if(rx[index] <= 0 || ry[index] <= 0)
                    {
                        rx[index] = ry[index] = 0;
                    }
                    round = round || rx[index] > 0;
                }
            }
            if(!round || width <= 0 || height <= 0)
            {
                return clipping(position(pixel_t(static_cast<float>(tame(x))), pixel_t(static_cast<float>(tame(y))),
                                         pixel_t(static_cast<float>(tame(width))), pixel_t(static_cast<float>(tame(height)))),
                                border_radiuses(), parent, true, true, transform_depth);
            }
            // https://drafts.csswg.org/css-backgrounds-3/#corner-overlap
            double scale = 1;
            for(const auto& [sum, side] : {std::pair<double, double>(rx[0] + rx[1], width), {rx[2] + rx[3], width},
                                           {ry[0] + ry[3], height}, {ry[1] + ry[2], height}})
            {
                if(sum > side)
                {
                    scale = std::min(scale, side / sum);
                }
            }
            outline_writer out;
            const double   r = x + width, b = y + height;
            for(int index = 0; index < 4; index++)
            {
                rx[index] *= scale;
                ry[index] *= scale;
            }
            auto corner = [&](int index, spot center, double from, spot to) {
                if(rx[index] > 0)
                {
                    out.ellipse(center, rx[index], ry[index], 0, from, pi_value / 2, to);
                }
            };
            out.move({x + rx[0], y});
            out.line({r - rx[1], y});
            corner(1, {r - rx[1], y + ry[1]}, -pi_value / 2, {r, y + ry[1]});
            out.line({r, b - ry[2]});
            corner(2, {r - rx[2], b - ry[2]}, 0, {r - rx[2], b});
            out.line({x + rx[3], b});
            corner(3, {x + rx[3], b - ry[3]}, pi_value / 2, {x, b - ry[3]});
            out.line({x, y + ry[0]});
            corner(0, {x + rx[0], y + ry[0]}, pi_value, {x + rx[0], y});
            return out.finish(false, parent, transform_depth);
        }
    } // namespace

    namespace
    {
        struct outline_bounds
        {
            float left = 0, top = 0, right = 0, bottom = 0;
            bool  empty = true;

            explicit outline_bounds(const clip_outline& outline)
            {
                for(const auto& ring : outline.rings)
                {
                    for(const auto& corner : ring)
                    {
                        left   = empty ? corner.x : std::min(left, corner.x);
                        top    = empty ? corner.y : std::min(top, corner.y);
                        right  = empty ? corner.x : std::max(right, corner.x);
                        bottom = empty ? corner.y : std::max(bottom, corner.y);
                        empty  = false;
                    }
                }
            }
            bool apart(const outline_bounds& other) const
            {
                return empty || other.empty || right <= other.left || other.right <= left || bottom <= other.top ||
                       other.bottom <= top;
            }
        };

        // A side of a ring that is not horizontal, from its upper end to its lower end
        struct slope
        {
            double x0, y0, x1, y1;
            int    turn;
            size_t part;

            double at(double y) const
            {
                return x0 + (x1 - x0) * (y - y0) / (y1 - y0);
            }
        };

        // More sides than this take too long to cut into pieces.
        constexpr size_t most_slopes = 20000;
        constexpr double thin        = 1e-6;
    } // namespace

    clipping make_outline_clipping(clip_outline outline, const clipping* parent, int transform_depth)
    {
        const outline_bounds box(outline);
        return clipping(position(pixel_t(box.left), pixel_t(box.top), pixel_t(box.right - box.left), pixel_t(box.bottom - box.top)),
                        std::make_shared<const clip_outline>(std::move(outline)), parent, transform_depth);
    }

    // Cuts the plane into horizontal bands in which no two sides cross, and keeps the pieces that are inside.
    // All pieces turn the same way, so that they can lie side by side in one outline.
    clip_outline combine_outlines(const std::vector<clip_outline>& parts, bool all)
    {
        if(parts.size() == 1)
        {
            return parts[0];
        }
        clip_outline                out;
        std::vector<outline_bounds> bounds;
        std::vector<slope>          slopes;
        bool                        apart = true, same_rule = true;
        for(size_t index = 0; index < parts.size(); index++)
        {
            bounds.emplace_back(parts[index]);
            for(size_t other = 0; other < index && apart; other++)
            {
                apart = bounds[index].apart(bounds[other]);
            }
            same_rule = same_rule && parts[index].even_odd == parts[0].even_odd;
            for(const auto& ring : parts[index].rings)
            {
                for(size_t at = 0; at < ring.size(); at++)
                {
                    const pointF &from = ring[at], &to = ring[(at + 1) % ring.size()];
                    if(from.y < to.y)
                    {
                        slopes.push_back({from.x, from.y, to.x, to.y, 1, index});
                    } else if(to.y < from.y)
                    {
                        slopes.push_back({to.x, to.y, from.x, from.y, -1, index});
                    }
                }
            }
        }
        if(!all && ((apart && same_rule) || slopes.size() > most_slopes))
        {
            out.even_odd = same_rule && !parts.empty() && parts[0].even_odd;
            for(const auto& part : parts)
            {
                out.rings.insert(out.rings.end(), part.rings.begin(), part.rings.end());
            }
            return out;
        }
        if(all && slopes.size() > most_slopes)
        {
            return parts[0];
        }

        std::sort(slopes.begin(), slopes.end(), [](const slope& one, const slope& two) { return one.y0 < two.y0; });
        std::vector<double> levels;
        for(size_t index = 0; index < slopes.size(); index++)
        {
            const slope& one = slopes[index];
            levels.push_back(one.y0);
            levels.push_back(one.y1);
            for(size_t next = index + 1; next < slopes.size() && slopes[next].y0 < one.y1; next++)
            {
                const slope& two = slopes[next];
                const double from = two.y0, to = std::min(one.y1, two.y1);
                const double before = one.at(from) - two.at(from), after = one.at(to) - two.at(to);
                if((before < 0 && after > 0) || (before > 0 && after < 0))
                {
                    levels.push_back(from + (to - from) * before / (before - after));
                }
            }
        }
        std::sort(levels.begin(), levels.end());

        struct piece
        {
            const slope *left, *right;
            size_t       ring;
        };
        std::vector<piece>                            above, now;
        std::vector<const slope*>                     active;
        std::vector<std::pair<double, const slope*>> order;
        std::vector<int>                              winding(parts.size());
        size_t                                        next = 0;
        const size_t                                  wanted = all ? parts.size() : 1;
        for(size_t level = 1, last = 0; level < levels.size(); level++)
        {
            const double top = levels[last], bottom = levels[level], middle = (top + bottom) / 2;
            if(bottom - top < thin)
            {
                continue;
            }
            last = level;
            while(next < slopes.size() && slopes[next].y0 < middle)
            {
                active.push_back(&slopes[next++]);
            }
            active.erase(std::remove_if(active.begin(), active.end(), [&](const slope* side) { return side->y1 <= middle; }),
                         active.end());
            order.clear();
            for(const slope* side : active)
            {
                order.emplace_back(side->at(middle), side);
            }
            std::sort(order.begin(), order.end());
            std::fill(winding.begin(), winding.end(), 0);
            now.clear();
            size_t       inside = 0;
            const slope* left   = nullptr;
            for(const auto& item : order)
            {
                const slope* side = item.second;
                int&         turns = winding[side->part];
                auto         covered = [&] { return parts[side->part].even_odd ? turns % 2 != 0 : turns != 0; };
                const bool   before  = covered();
                turns               += side->turn;
                const bool after     = covered();
                const bool was_in    = inside >= wanted;
                inside              += after ? !before : 0;
                inside              -= before ? !after : 0;
                const bool is_in     = inside >= wanted;
                if(is_in && !was_in)
                {
                    left = side;
                } else if(was_in && !is_in && left && item.first - left->at(middle) > thin)
                {
                    const pointF left_end(static_cast<float>(left->at(bottom)), static_cast<float>(bottom));
                    const pointF right_end(static_cast<float>(side->at(bottom)), static_cast<float>(bottom));
                    auto         same = std::find_if(above.begin(), above.end(), [&](const piece& old) {
                        return old.left == left && old.right == side;
                    });
                    if(same != above.end())
                    {
                        // The piece of the band above goes on.
                        out.rings[same->ring][2] = right_end;
                        out.rings[same->ring][3] = left_end;
                        now.push_back(*same);
                        continue;
                    }
                    now.push_back({left, side, out.rings.size()});
                    out.rings.push_back({pointF(static_cast<float>(left->at(top)), static_cast<float>(top)),
                                         pointF(static_cast<float>(side->at(top)), static_cast<float>(top)), right_end, left_end});
                }
            }
            above.swap(now);
        }
        return out;
    }

    clip_outline svg_clip::resolve() const
    {
        std::vector<clip_outline> outlines;
        for(const auto& item : parts)
        {
            const clipping region = item.shape.resolve(position(), border_radiuses());
            outlines.push_back(region.outline() ? *region.outline() : clip_outline());
            if(item.clip)
            {
                outlines.back() = combine_outlines({outlines.back(), item.clip->resolve()}, true);
            }
        }
        clip_outline result = combine_outlines(outlines, false);
        return clip ? combine_outlines({result, clip->resolve()}, true) : result;
    }

    bool clip_outline::contains(float x, float y) const
    {
        int winding = 0, crossings = 0;
        for(const auto& ring : rings)
        {
            for(size_t index = 0; index < ring.size(); index++)
            {
                const pointF& from = ring[index];
                const pointF& to   = ring[(index + 1) % ring.size()];
                if((from.y <= y) == (to.y <= y))
                {
                    continue;
                }
                const double at = from.x + (static_cast<double>(y) - from.y) * (static_cast<double>(to.x) - from.x) /
                                               (static_cast<double>(to.y) - from.y);
                if(at > x)
                {
                    winding += from.y <= y ? 1 : -1;
                    crossings++;
                }
            }
        }
        return even_odd ? crossings % 2 != 0 : winding != 0;
    }

    bool clip_shape::parse(const css_token_vector& tokens)
    {
        static const struct
        {
            const char* name;
            clip_box    box;
        } boxes[] = {
            {"border-box",  clip_box_border },
            {"stroke-box",  clip_box_border },
            {"view-box",    clip_box_border },
            {"padding-box", clip_box_padding},
            {"content-box", clip_box_content},
            {"fill-box",    clip_box_content},
            {"margin-box",  clip_box_margin },
        };
        clip_shape shape;
        bool       has_shape = false, has_box = false;
        if(tokens.empty() || tokens.size() > 2)
        {
            return false;
        }
        if(tokens.size() == 1 && parse_url(tokens[0], shape.url))
        {
            shape.type = clip_shape_url;
            *this      = std::move(shape);
            return true;
        }
        for(const auto& token : tokens)
        {
            if(token.type == CV_FUNCTION)
            {
                if(has_shape || !read_function(token, shape))
                {
                    return false;
                }
                has_shape = true;
                continue;
            }
            const auto  name = token.ident();
            const auto* item = std::find_if(std::begin(boxes), std::end(boxes), [&](const auto& box) { return name == box.name; });
            if(has_box || item == std::end(boxes))
            {
                return false;
            }
            shape.box = item->box;
            has_box   = true;
        }
        if(!has_shape)
        {
            shape.type = clip_shape_box;
        }
        *this = std::move(shape);
        return true;
    }

    void clip_shape::for_each_length(const std::function<void(css_length&)>& func)
    {
        auto point = [&](clip_point& value) {
            func(value.x);
            func(value.y);
        };
        for(auto& length : lengths)
        {
            func(length);
        }
        point(center);
        for(auto* length : {&radius.top_left_x, &radius.top_left_y, &radius.top_right_x, &radius.top_right_y,
                            &radius.bottom_right_x, &radius.bottom_right_y, &radius.bottom_left_x, &radius.bottom_left_y})
        {
            func(*length);
        }
        for(auto& command : commands)
        {
            point(command.end);
            point(command.control[0]);
            point(command.control[1]);
        }
    }

    clipping clip_shape::resolve(const position& reference, const border_radiuses& corners, const clipping* parent,
                                 int transform_depth) const
    {
        const double x = number_of(reference.x), y = number_of(reference.y);
        const double width = number_of(reference.width), height = number_of(reference.height);
        // What a percentage refers to when it belongs to neither axis
        const double both = std::sqrt((width * width + height * height) / 2);
        auto         size = [](const css_length& length, double whole) {
            return tame(number_of(length.calc_percent(pixel_t(static_cast<float>(whole)))));
        };
        auto offset = [&](const clip_point& point) {
            const double dx = size(point.x, width), dy = size(point.y, height);
            return spot{point.far_x ? width - dx : dx, point.far_y ? height - dy : dy};
        };

        if(type == clip_shape_box || type == clip_shape_none)
        {
            return resolve_box(x, y, width, height, &corners, parent, transform_depth);
        }
        if(type == clip_shape_inset || type == clip_shape_rect || type == clip_shape_xywh)
        {
            double left, top, w, h;
            if(type == clip_shape_xywh)
            {
                left = size(lengths[0], width);
                top  = size(lengths[1], height);
                w    = size(lengths[2], width);
                h    = size(lengths[3], height);
            } else
            {
                const double right = size(lengths[1], width), bottom = size(lengths[2], height);
                top  = size(lengths[0], height);
                left = size(lengths[3], width);
                w    = type == clip_shape_rect ? right - left : width - left - right;
                h    = type == clip_shape_rect ? bottom - top : height - top - bottom;
            }
            border_radiuses round;
            if(rounded)
            {
                // Percentages refer to the reference box.
                auto set = [&](pixel_t& to_x, const css_length& from_x, pixel_t& to_y, const css_length& from_y) {
                    to_x = pixel_t(static_cast<float>(size(from_x, width)));
                    to_y = pixel_t(static_cast<float>(size(from_y, height)));
                };
                set(round.top_left_x, radius.top_left_x, round.top_left_y, radius.top_left_y);
                set(round.top_right_x, radius.top_right_x, round.top_right_y, radius.top_right_y);
                set(round.bottom_right_x, radius.bottom_right_x, round.bottom_right_y, radius.bottom_right_y);
                set(round.bottom_left_x, radius.bottom_left_x, round.bottom_left_y, radius.bottom_left_y);
            }
            return resolve_box(x + left, y + top, w, h, rounded ? &round : nullptr, parent, transform_depth);
        }

        outline_writer out;
        if(type == clip_shape_circle || type == clip_shape_ellipse)
        {
            const spot   middle = offset(center);
            const double near_x = std::min(std::fabs(middle.x), std::fabs(width - middle.x));
            const double near_y = std::min(std::fabs(middle.y), std::fabs(height - middle.y));
            const double far_x  = std::max(std::fabs(middle.x), std::fabs(width - middle.x));
            const double far_y  = std::max(std::fabs(middle.y), std::fabs(height - middle.y));
            double       rx = 0, ry = 0;
            if(type == clip_shape_circle)
            {
                switch(extent[0])
                {
                case clip_extent_length:
                    rx = size(lengths[0], both);
                    break;
                case clip_extent_closest_side:
                    rx = std::min(near_x, near_y);
                    break;
                case clip_extent_farthest_side:
                    rx = std::max(far_x, far_y);
                    break;
                case clip_extent_closest_corner:
                    rx = std::hypot(near_x, near_y);
                    break;
                case clip_extent_farthest_corner:
                    rx = std::hypot(far_x, far_y);
                    break;
                }
                ry = rx;
            } else
            {
                auto axis = [&](int index, double whole, double near_side, double far_side) {
                    switch(extent[index])
                    {
                    case clip_extent_closest_side:
                        return near_side;
                    case clip_extent_farthest_side:
                        return far_side;
                    // An ellipse with the proportions of the sides that goes through the corner
                    case clip_extent_closest_corner:
                        return near_side * std::sqrt(2.0);
                    case clip_extent_farthest_corner:
                        return far_side * std::sqrt(2.0);
                    default:
                        return size(lengths[index], whole);
                    }
                };
                rx = axis(0, width, near_x, far_x);
                ry = axis(1, height, near_y, far_y);
            }
            const spot place = {x + middle.x, y + middle.y};
            if(rx <= 0 || ry <= 0)
            {
                return resolve_box(place.x, place.y, 0, 0, nullptr, parent, transform_depth);
            }
            const spot start = {place.x + rx, place.y};
            out.move(start);
            out.ellipse(place, rx, ry, 0, 0, 2 * pi_value, start);
            return out.finish(false, parent, transform_depth);
        }

        out.move({x, y});
        spot curve, bow; // the last control point of a cubic and of a quadratic curve
        char last = 'Z';
        for(const auto& command : commands)
        {
            const spot from = out.now();
            auto       from_box = [&](const clip_point& point) {
                const spot value = offset(point);
                return spot{x + value.x, y + value.y};
            };
            auto from_spot = [&](const spot& base, const clip_point& point) {
                return spot{base.x + size(point.x, width), base.y + size(point.y, height)};
            };
            spot to = command.relative ? from_spot(from, command.end) : from_box(command.end);
            auto control = [&](int index) {
                switch(command.anchor[index])
                {
                case clip_anchor_start:
                    return from_spot(from, command.control[index]);
                case clip_anchor_end:
                    return from_spot(to, command.control[index]);
                default:
                    return from_box(command.control[index]);
                }
            };
            auto quadratic = [&](const spot& by) {
                out.cubic({from.x + (by.x - from.x) * 2 / 3, from.y + (by.y - from.y) * 2 / 3},
                          {to.x + (by.x - to.x) * 2 / 3, to.y + (by.y - to.y) * 2 / 3}, to);
            };
            switch(command.type)
            {
            case 'M':
                out.move(to);
                break;
            case 'H':
                to.y = from.y;
                out.line(to);
                break;
            case 'V':
                to.x = from.x;
                out.line(to);
                break;
            case 'L':
                out.line(to);
                break;
            case 'C':
            case 'S':
                {
                    spot one = from;
                    if(command.type == 'C')
                    {
                        one = control(0);
                    } else if(last == 'C' || last == 'S')
                    {
                        one = {2 * from.x - curve.x, 2 * from.y - curve.y};
                    }
                    curve = control(1);
                    out.cubic(one, curve, to);
                    break;
                }
            case 'Q':
                bow = control(0);
                quadratic(bow);
                break;
            case 'T':
                bow = last == 'Q' || last == 'T' ? spot{2 * from.x - bow.x, 2 * from.y - bow.y} : from;
                quadratic(bow);
                break;
            case 'A':
                out.arc(size(command.control[0].x, command.one_radius ? both : width),
                        size(command.control[0].y, command.one_radius ? both : height), command.angle * pi_value / 180,
                        command.large, command.clockwise, to);
                break;
            default:
                out.close();
                break;
            }
            last = command.type;
        }
        return out.finish(even_odd, parent, transform_depth);
    }
} // namespace litehtml
