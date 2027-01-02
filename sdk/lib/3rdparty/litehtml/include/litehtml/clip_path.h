#ifndef LITEHTML_CLIP_PATH_H
#define LITEHTML_CLIP_PATH_H

#include "borders.h"
#include "clipping.h"
#include "css_length.h"
#include "css_tokenizer.h"
#include "types.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace litehtml
{
    enum clip_box
    {
        clip_box_border, // also stroke-box and view-box, which mean the same outside of SVG
        clip_box_padding,
        clip_box_content, // also fill-box
        clip_box_margin,
    };

    // A point of the reference box. The far flags measure an offset from the right or the bottom edge.
    struct clip_point
    {
        css_length x{0};
        css_length y{0};
        bool       far_x = false;
        bool       far_y = false;
    };

    // What the control points of a curve are measured from
    enum clip_anchor
    {
        clip_anchor_origin,
        clip_anchor_start,
        clip_anchor_end,
    };

    // One step of an outline, with the letters of SVG path data: M L H V C S Q T A Z
    struct clip_command
    {
        char       type     = 'Z';
        bool       relative = false; // the end is measured from the current point
        clip_point end;
        // The control points of a curve; the first one has the radii of an arc.
        clip_point  control[2];
        clip_anchor anchor[2] = {clip_anchor_origin, clip_anchor_origin};
        bool        one_radius = false; // percentages refer to both sides of the box
        bool        large      = false;
        bool        clockwise  = false;
        float       angle      = 0; // degrees
    };

    enum clip_shape_type
    {
        clip_shape_none,
        clip_shape_box,     // the reference box with its round corners
        clip_shape_inset,   // lengths: top, right, bottom, left
        clip_shape_rect,    // lengths: the same edges, all from the top left corner
        clip_shape_xywh,    // lengths: x, y, width, height
        clip_shape_circle,  // center, and lengths[0] or extent[0]
        clip_shape_ellipse, // center, and lengths or extent for each axis
        clip_shape_path,    // polygon(), path() and shape()
        clip_shape_url,     // url, a clipPath element of the page
    };

    enum clip_extent
    {
        clip_extent_length,
        clip_extent_closest_side,
        clip_extent_farthest_side,
        clip_extent_closest_corner,
        clip_extent_farthest_corner,
    };

    // The value of clip-path: https://drafts.csswg.org/css-masking-1/#the-clip-path
    struct clip_shape
    {
        clip_shape_type           type = clip_shape_none;
        clip_box                  box  = clip_box_border;
        css_length                lengths[4];
        clip_extent               extent[2] = {clip_extent_closest_side, clip_extent_closest_side};
        clip_point                center;
        bool                      rounded = false;
        css_border_radius         radius;
        bool                      even_odd = false;
        std::vector<clip_command> commands;
        std::string               url;

        bool is_none() const
        {
            return type == clip_shape_none;
        }

        bool parse(const css_token_vector& tokens);
        void for_each_length(const std::function<void(css_length&)>& func);
        // The region that the shape leaves of a reference box, whose corners have the given radii.
        clipping resolve(const position& reference, const border_radiuses& corners, const clipping* parent = nullptr,
                         int transform_depth = 0) const;
    };

    // The content of a clipPath element of an SVG image, in pixels from the corner of the clipped box.
    // A point is inside when one of the parts contains it. A clip limits its part, or all of them, further.
    struct svg_clip
    {
        struct part
        {
            clip_shape                      shape;
            std::shared_ptr<const svg_clip> clip;
        };
        std::vector<part>               parts;
        std::shared_ptr<const svg_clip> clip;

        clip_outline resolve() const;
    };

    // The points that are in one of the outlines, or in all of them
    clip_outline combine_outlines(const std::vector<clip_outline>& parts, bool all);
    clipping     make_outline_clipping(clip_outline outline, const clipping* parent, int transform_depth);
} // namespace litehtml

#endif // LITEHTML_CLIP_PATH_H
