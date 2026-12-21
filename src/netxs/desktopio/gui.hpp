// Copyright (c) Dmitry Sapozhnikov
// Licensed under the MIT license.

#pragma once

#if defined(_WIN32)
    #undef GetGlyphIndices
    #include <msctf.h>      // TSF
    #include <wrl\client.h> // ComPtr
    using Microsoft::WRL::ComPtr;
    #pragma comment(lib, "Gdi32")
    #pragma comment(lib, "ole32.lib")
    #pragma comment(lib, "oleaut32.lib")
#endif

#define ok2(...) [&](){ auto hr = __VA_ARGS__; if (hr != S_OK) log(utf::to_hex(hr), " ", #__VA_ARGS__); return hr == S_OK; }()

namespace netxs::gui
{
    namespace e2 = netxs::events::userland::e2;
    namespace vkey = netxs::input::vkey;

    using namespace ui;
    using bits = netxs::raster<std::span<argb>>;
    using byts = std::vector<byte>;
    using gray = netxs::raster<byts>;
    using shad = netxs::misc::shadow<gray>;

    static constexpr auto debug_foci = faux;

    struct font_style
    {
        static constexpr auto regular     = 0;
        static constexpr auto italic      = 1;
        static constexpr auto bold        = 2;
        static constexpr auto bold_italic = bold | italic;
        static constexpr auto count       = 4;
        static auto str(si32 style_id)
        {
            return style_id == regular     ? "regular"
                 : style_id == italic      ? "italic"
                 : style_id == bold        ? "bold"
                 : style_id == bold_italic ? "bold|italic" : "na";
        }
    };

    struct cfg_t
    {
        using axis_vals_t = std::array<std::map<si32/*Axis tag*/, fp32>, font_style::count>;

        static constexpr auto ft_tag(auto&& tag)
        {
            return (tag[0] << 24) | (tag[1] << 16) | (tag[2] << 8) | (tag[3] << 0);
        }
        static auto ft_untag(si32 tag)
        {
            auto host_endian_tag = netxs::betoh(tag);
            auto tag_str = text{ (char*)&host_endian_tag, 4 };
            return tag_str;
        }

        si32            win_state{};    // cfg_t: .
        bool            antialiasing{}; // cfg_t: .
        span            blink_rate{};   // cfg_t: .
        twod            wincoord{};     // cfg_t: .
        twod            gridsize{};     // cfg_t: .
        si32            cell_height{};  // cfg_t: .
        std::list<text> font_names;     // cfg_t: Font family list.
        axis_vals_t     font_axes;      // cfg_t: Array of maps<axis_4byte_tag, fp32_value>.
    };

    struct layer
    {
        static constexpr auto hidden = twod{ -32000, -32000 };

        using tset = std::list<ui32>;

        arch  hdc; // layer: Layer bitmap handle.
        arch hWnd; // layer: Hosting OS window handle.
        rect effective_area; // layer: Layer's current area (most actual).
        rect allocated_area; // layer: The last allocated area for the layer (actual->allocated->presented).
        rect presented_area; // layer: The last rect with which the fg-layer was presented.
        rect unfocused_area; // layer: The last rect with which the wm-layer was presented.
        bits data; // layer: Layer bitmap (allocated_area).
        regs sync; // layer: Dirty region list.
        bool live; // layer: Should the layer be presented.
        tset klok; // layer: Active timer list.

        #if !defined(_WIN32) && !defined(__APPLE__) // X11 only.
            arch& wm_hdc  = hdc;  // OR=0 WM anchor layer.
            arch& wm_hWnd = hWnd; // OR=0 WM anchor layer.
            arch  fg_hdc  = {}; // OR=1 foreground layer.
            arch  fg_hWnd = {}; // OR=1 foreground layer.
            arch  bg_hdc  = {}; // OR=1 background layer.
            arch  bg_hWnd = {}; // OR=1 background layer.
            ui32  shm_offset = {}; // Offset in bytes.
            ui32  shm_pixel_limit{}; // Buffer pixel limit in pixels (argb).
            bool  mouse_input_state = {};
            bool  windowsized = {};
            //ui16  seq_num = 0xFFFF; // X11 request sequence number for layer output tracking. (for double buffering)

            //void set_seq_num(auto& session, ui16 new_seq_num)
            //{
            //    seq_num = new_seq_num;
            //    session.received_replies[seq_num].store(true, std::memory_order_release);
            //    //if constexpr (debugmode) log("Frame seq=%%", seq_num);
            //}
            void swap_backing()
            {
                std::swap(fg_hdc,  bg_hdc);
                std::swap(fg_hWnd, bg_hWnd);
            }
        #endif

        layer()
            :  hdc{},
              hWnd{},
              effective_area{ .size = dot_11 },
              allocated_area{ .coor = dot_mx },
              presented_area{ .coor = dot_mx },
              live{ faux }
        { }
        void hide() { live = faux; }
        void show() { live = true; }
        auto resized() { return effective_area.size != allocated_area.size; }
        void wipe()
        {
            std::memset((void*)data.data(), 0, (sz_t)data.size().x * data.size().y * sizeof(argb));
        }
        template<bool Forced = faux>
        void strike(rect r)
        {
            if constexpr (Forced)
            {
                sync.clear();
                sync.push_back(r);
            }
            else
            {
                // Unoptimal rendering.
                //sync.push_back(r);
                //return;
                if (sync.empty()) sync.push_back(r);
                else
                {
                    auto& back = sync.back();
                    if (back.nearby(r) // Connected
                     || back.trim({{ -dot_mx.x / 2, r.coor.y }, { dot_mx.x, r.size.y }})) // or on the same line.
                    {
                        back.unitewith(r);
                    }
                    else sync.push_back(r);
                }
            }
        }
    };

    struct fonts
    {
        template<class T>
        using sptr = netxs::sptr<T>;
        using ft_library_sptr = sptr<std::remove_pointer_t<FT_Library>>;
        using irgb = netxs::irgb<fp32>;

        bool initialized{ true }; // fonts: Set faux if something is going wrong.

        struct color_type
        {
            static constexpr auto _counter = 1 + __COUNTER__;
            static constexpr auto mono = __COUNTER__ - _counter;
            static constexpr auto sbix = __COUNTER__ - _counter;
            static constexpr auto cbdt = __COUNTER__ - _counter;
            static constexpr auto cblc = __COUNTER__ - _counter;
            static constexpr auto colr = __COUNTER__ - _counter;
            static constexpr auto svg  = __COUNTER__ - _counter;
        };
        struct axis_rec_t
        {
            text name;
            fp32 def;
            fp32 min;
            fp32 max;
        };
        struct bare_face_t
        {
            os::fs::path           file_path;
            os::fs::file_time_type file_stamp;
            si32                   face_index{};
            si32                   face_flags{};
            si32                   style_flags{};
            si32                   num_glyphs{};
            text                   family_name;
            text                   style_name;
            limits<twod>           bbox;
            ui16                   units_per_EM{};
            si16                   ascender{};
            si16                   descender{};
            si16                   height{};
            si16                   max_advance_width{};
            si16                   max_advance_height{};
            si16                   underline_position{};
            si16                   underline_thickness{};
            si16                   strikethroughPosition{};
            si16                   strikethroughThickness{};
            si16                   xHeight{};
            si16                   capHeight{};
            si16                   lineGap{};
            si32                   is_color{ fonts::color_type::mono };
            bool                   is_monospaced{};
            bool                   is_italic{};
            si16                   weight_value{};
            si32                   stretch_value{ 5 };
            std::unordered_map<si32, std::bitset<256>> unicode_ranges; // Supported characters map split by 256 codepoint blocks (from 0 up to 10FFFF/256 + 1).
            std::map<si32/*tag*/, axis_rec_t> axes_map;
            bool                   is_variable_font{};
            bool                   valid{};
            bool                   mssymbol_codepage{}; // Non Unicode code page.
            axis_rec_t             width_target{};
            axis_rec_t             weight_target{};
            axis_rec_t             italic_target{};
            std::vector<irgb>      palette; // CPAL cached palette in rgb-linear space.
            std::unordered_map<si32, imagens::docs> svg_cache; // Face specific SVG-document cache. We storing several documents for the currentColor workaround.

            auto get_weight_str() const
            {
                if (weight_target.min != weight_target.max)
                {
                    return utf::fprint("%%-%%-%%", weight_target.min, weight_target.def, weight_target.max);
                }
                else
                {
                    return utf::fprint("%%", weight_target.def);
                }
            }
            auto get_style_str() const
            {
                auto style_str = text{};
                if (is_italic)
                {
                    style_str += style_name;
                    for (auto& [tag, name_limits] : axes_map)
                    {
                        if (name_limits.min != name_limits.max)
                        {
                            style_str += utf::fprint(" %tag%[%min%-%def%-%max%]", cfg_t::ft_untag(tag), name_limits.min, name_limits.def, name_limits.max);
                        }
                    }
                }
                else
                {
                    for (auto& [tag, name_limits] : axes_map)
                    {
                        if (name_limits.min != name_limits.max)
                        {
                            style_str += utf::fprint("%tag%[%min%-%def%-%max%] ", cfg_t::ft_untag(tag), name_limits.min, name_limits.def, name_limits.max);
                        }
                    }
                    style_str += style_name;
                }
                return style_str;
            }
            auto get_width_class_id() const
            {
                auto width_class_id = ((si32)width_target.min << 16) + ((si32)width_target.def << 8) + (si32)width_target.max;
                return width_class_id;
            }
            static auto get_width_class_str(si32 width_class_id)
            {
                auto min = (width_class_id >> 16) & 0xFF;
                auto def = (width_class_id >> 8) & 0xFF;
                auto max = width_class_id & 0xFF;
                if (min != max)
                {
                    return utf::fprint("%%-%%-%%%%", min, def, max, '%');
                }
                else
                {
                    return utf::fprint("%%%%", def, '%');
                }
            }
        };
        struct loaded_font_file_t
        {
            std::vector<byte> buffer;

            explicit operator bool () { return !buffer.empty(); }

            loaded_font_file_t(os::fs::path const& path)
            {
                if (!os::io::load_file(path, buffer))
                {
                    buffer = {};
                }
            }
        };
        struct fthb_pair_t
        {
            FT_Face    ft_face;
            hb_font_t* hb_font;

            fthb_pair_t(FT_Face f, hb_font_t* h)
                : ft_face{ f },
                  hb_font{ h }
            {
                ::hb_ft_font_set_load_flags(hb_font, FT_LOAD_DEFAULT | FT_LOAD_TARGET_LIGHT);
            }
            fthb_pair_t(FT_Face f)
                : ft_face{ f },
                  hb_font{ ::hb_ft_font_create(f, nullptr) }
            {
                ::hb_ft_font_set_load_flags(hb_font, FT_LOAD_DEFAULT | FT_LOAD_TARGET_LIGHT);
            }
            ~fthb_pair_t()
            {
                ::hb_font_destroy(hb_font);
                ::FT_Done_Face(ft_face);
            }
        };
        struct face_inst_t
        {
            static constexpr auto cache_size = 4;

            struct fthb_cache_t
            {
                sptr<fthb_pair_t> fthb_pair;
                fp32              em_height{};
            };

            sptr<bare_face_t>                    bare_face_ptr;
            std::array<fthb_cache_t, cache_size> fthb_pair_cache;
            sptr<loaded_font_file_t>             loaded_file;
            fp32                                 transform{};
            fp32                                 em_height{};
            fp32                                 transform_letters{};
            fp32                                 em_height_letters{};
            fp32                                 penalty{};
            fp2d                                 actual_sz{};
            fp2d                                 base_line{};
            rect                                 underline{}; // face_inst_t: Underline rectangle block within the cell.
            rect                                 doubline1{}; // face_inst_t: The first line of the double underline: at the top of the rect.
            rect                                 doubline2{}; // face_inst_t: The second line of the double underline: at the bottom.
            rect                                 strikeout{}; // face_inst_t: Strikethrough rectangle block within the cell.
            rect                                 overline{};  // face_inst_t: Overline rectangle block within the cell.
            rect                                 dashline{};  // face_inst_t: Dashed underline rectangle block within the cell.
            rect                                 wavyline{};  // face_inst_t: Wavy underline outer rectangle block within the cell.

            void load_palette()
            {
                auto ft_face = fthb_pair_cache[0].fthb_pair->ft_face;
                auto data = FT_Palette_Data{};
                auto ft_palette = (FT_Color*)nullptr;
                if (FT_Err_Ok == ::FT_Palette_Data_Get(ft_face, &data))
                if (FT_Err_Ok == ::FT_Palette_Select(ft_face, 0, &ft_palette)) // Take the fisrt existing palette (index 0).
                {
                    auto& palette = bare_face_ptr->palette;
                    palette.resize(data.num_palette_entries);
                    for (auto i = 0u; i < data.num_palette_entries; ++i)
                    {
                        auto& c = ft_palette[i];
                        palette[i] = irgb::nonpma_srgb_to_pma_linear(argb{ c.red, c.green, c.blue, c.alpha });
                    }
                }
            }
            auto select_face_by_em_height(fp32 custom_height, si32 /*cache_index*/)
            {
                //todo ?implement caching
                auto& slot = fthb_pair_cache[0];
                auto& inst = *(slot.fthb_pair);
                if (slot.em_height != custom_height)
                {
                    slot.em_height = custom_height;
                    ::FT_Set_Char_Size(inst.ft_face, 0, (si32)(custom_height * 64.0f + 0.5f), 0, 0); // Too expensive.
                    ::hb_ft_font_changed(inst.hb_font);                                              //
                }
                return std::pair{ inst.hb_font, inst.ft_face };
            }
            auto load_from_file(fonts& fcache, auto& family_ref, si32 style_id)
            {
                auto& file_path = bare_face_ptr->file_path;
                auto  utf8_path = file_path.generic_string();
                auto& loaded_file_ptr = fcache.loaded_files[utf8_path];
                if (!loaded_file_ptr)
                {
                    loaded_file_ptr = ptr::shared(loaded_font_file_t{ file_path });
                }
                loaded_file = loaded_file_ptr;
                auto& file_buff = *(loaded_file);
                auto raw_face = (FT_Face)nullptr;
                if ((!file_buff && !os::io::load_file(file_path, file_buff.buffer))
                    || FT_Err_Ok != ::FT_New_Memory_Face(fcache.ft_library.get(), file_buff.buffer.data(), (FT_Long)file_buff.buffer.size(), bare_face_ptr->face_index, &raw_face)) // Read a whole font/collection file (relatively slow, e.g. with 30Mb font files).
                {
                    log("%%Failed to load font style from family '%family_name%': style_id=%% file='%filename%'", prompt::gui, family_ref.family_name, font_style::str(style_id), utf8_path);
                    bare_face_ptr->valid = faux;
                }
                else
                {
                    log("%%Loaded font style from family '%family_name%': %iscolor%, index %index%, style=%%", prompt::gui, family_ref.family_name, family_ref.is_color != fonts::color_type::mono ? "color" : "monochromatic", fcache.font_fallback.size(), font_style::str(style_id));
                    // Apply axes.
                    if (bare_face_ptr->is_variable_font)
                    {
                        auto amaster = (FT_MM_Var*)nullptr;
                        if (FT_Err_Ok == ::FT_Get_MM_Var(raw_face, &amaster))
                        {
                            auto coords = std::vector<FT_Fixed>(amaster->num_axis);
                            auto& target_axes = fcache.primary_axes[style_id];
                            for (auto i = 0u; i < amaster->num_axis; i++)
                            {
                                auto& axis = amaster->axis[i];
                                auto final_value = axis.def / 65536.0f;
                                if (auto it = target_axes.find(axis.tag); it != target_axes.end()) // Use if it is.
                                {
                                    final_value = std::clamp(it->second, axis.minimum / 65536.0f, axis.maximum / 65536.0f);
                                }
                                coords[i] = (FT_Fixed)(final_value * 65536.0f);
                            }
                            ::FT_Set_Var_Design_Coordinates(raw_face, amaster->num_axis, coords.data());
                            ::FT_Set_Char_Size(raw_face, 0, raw_face->units_per_EM * 64, 72, 72); // Trigger to apply axes. "Dummy" scale to force metrics refresh (1 char unit = 1 font unit)
                            ::FT_Done_MM_Var(fcache.ft_library.get(), amaster);
                        }
                    }
                    fthb_pair_cache[0].fthb_pair = ptr::shared<fthb_pair_t>(raw_face);
                    if (bare_face_ptr->is_color != fonts::color_type::mono) // Cache palette.
                    {
                        load_palette();
                    }
                    return true;
                }
                return faux;
            }
        };
        struct font_family_t
        {
            view                                       family_name;     // font_family_t: .
            os::fs::file_time_type                     file_stamp{};    // font_family_t: .
            bool                                       is_monospaced{}; // font_family_t: .
            si32                                       is_color{};      // font_family_t: .
            bool                                       is_sorted{};     // font_family_t: .
            bool                                       is_fixed{};      // font_family_t: The font family is specified in configuration.
            bool                                       is_invalid{};    // font_family_t: The font family failed to load (e.g., the font file became inaccessible).
            bool                                       non_square{};    // font_family_t: width/height != 1.
            std::unordered_map<si32, std::bitset<256>> unicode_ranges;  // font_family_t: Supported characters map split by 256 codepoint blocks (from 0 up to 10FFFF/256 + 1).
            std::vector<face_inst_t>                   bare_face_list;  // font_family_t: A full font face list for the specific family (sorted by asc weight then file_stamp).

            auto first_class() const
            {
                return is_fixed && (is_monospaced || is_color);
            }
        };
        struct font_face_t
        {
            fonts&                                                  fcache;
            font_family_t&                                          family_ref;
            std::array<std::vector<face_inst_t>, font_style::count> sorted_face_list; // Sorted list of faces for selecting regular/italic/bold/bold_italic faces.

            fp32 base_descent{ 1.f };
            fp32 base_ascent{ 1.f };
            fp2d base_underline{};
            fp2d base_strikeout{};
            fp2d base_overline{};
            si32 base_emheight{};
            si32 base_x_height{ 1 };
            fp2d facesize{ 1.f, 1.f }; // Typeface cell size.
            fp32 ratio{};
            si32 color{ fonts::color_type::mono };
            bool fixed{ faux }; // Preserve specified font order.
            bool monospaced{ faux };
            text font_name;

            font_face_t(font_face_t&&) = default;
            font_face_t(fonts& fcache, font_family_t& family_rec)
                : fcache{ fcache },
                  family_ref{ family_rec },
                  fixed{ true }
            {
                load_face();
            }
            font_face_t(fonts& fcache, font_family_t& family_rec, twod cellsz, bool isbase)
                : fcache{ fcache },
                  family_ref{ family_rec },
                  fixed{ isbase }
            {
                load_face();
                if (!isbase) recalc_metrics(cellsz, isbase);
            }
            font_face_t(fonts& fcache, font_family_t& family_rec, twod cellsz) // For synthetics only.
                : fcache{ fcache },
                  family_ref{ family_rec },
                  fixed{ true }
            {
                //todo
                load_synth_face(cellsz);
                //recalc_metrics(cellsz, true);
            }

            void sort_faces()
            {
                for (auto style_id : { font_style::regular, font_style::italic, font_style::bold, font_style::bold_italic })
                {
                    auto& sorted_list = sorted_face_list[style_id];
                    auto& target_axes = fcache.primary_axes[style_id];
                    auto target_ital = target_axes[cfg_t::ft_tag("ital")];
                    auto target_wdth = target_axes[cfg_t::ft_tag("wdth")];
                    auto target_wght = target_axes[cfg_t::ft_tag("wght")];
                    sorted_list = family_ref.bare_face_list;
                    auto calc_penalty = [&](auto& bare_face_rec) // CSS Level 4 matching rules
                    {
                        auto& rec = *(bare_face_rec.bare_face_ptr);
                        auto& p = bare_face_rec.penalty;
                        p = {};
                        // WIDTH. Match width first.
                        if (target_wdth < rec.width_target.min || target_wdth > rec.width_target.max)
                        {
                            auto closest_wdth = std::clamp(target_wdth, rec.width_target.min, rec.width_target.max);
                            p += std::abs(target_wdth - closest_wdth) * 100.0f;
                            p += 10000.0;
                        }
                        // ITALIC. If 'italic' requested, 'italic' faces are preferred over 'normal'.
                        auto req_it = target_ital > 0.5f;
                        auto has_it = rec.italic_target.max > 0.5f;
                        if (req_it != has_it)
                        {
                            p += 2000.0f; // Significant jump to separate styles.
                        }
                        //todo OBLIQUE.
                        // WEIGHT.
                        auto min_w = rec.weight_target.min;
                        auto max_w = rec.weight_target.max;
                        if (target_wght < min_w || target_wght > max_w)
                        {
                            auto diff = 0.0f;
                            if (target_wght >= 400.0f && target_wght <= 500.0f) // Weight matching rules:
                            {
                                diff = min_w > target_wght && min_w <= 500.0f ? min_w - target_wght            // 1. Look at [target...500]
                                     : min_w > 500.0f                         ? min_w - target_wght + 500.0f   // 2. Look at (500...1000] (Heavier)
                                                                              : target_wght - max_w + 1000.0f; // 3. Look at [1...target) (Lighter)
                            }
                            else if (target_wght < 400.0f)
                            {
                                diff = max_w < target_wght ? target_wght - max_w           // 1. Look at [1...target] (Lighter)
                                                           : min_w - target_wght + 500.0f; // 2. Look at (target...1000] (Heavier)
                            }
                            else // target_wght > 500.0f
                            {
                                diff = min_w > target_wght ? min_w - target_wght           // 1. Look at [target...1000] (Heavier)
                                                           : target_wght - max_w + 500.0f; // 2. Look at [1...target) (Lighter)
                            }
                            p += diff;
                        }
                        if (!rec.is_variable_font) // 4. VARIABLE VS STATIC. CSS implicitly prefers variable fonts (exact match).
                        {
                            p += 0.01f;
                        }
                    };
                    for (auto& bare_face_rec : sorted_list)
                    {
                        calc_penalty(bare_face_rec);
                    }
                    std::ranges::sort(sorted_list, std::ranges::less{}, &face_inst_t::penalty);
                }
                //log("Sort family '%%'", family_ref.family_name);
                //for (auto style_id : { font_style::regular, font_style::bold, font_style::italic, font_style::bold_italic })
                //{
                //    log("style_id=", font_style::str(style_id));
                //    auto& sorted_list = sorted_face_list[style_id];
                //    for (auto& bare_face_rec : sorted_list)
                //    {
                //        log("  face: weight=%% stretch=%% italic=%%", bare_face_rec.bare_face_ptr->weight_value, bare_face_rec.bare_face_ptr->stretch_value, bare_face_rec.bare_face_ptr->is_italic);
                //    }
                //}
            }
            void load_face()
            {
                sort_faces();
                auto get = [&](si32 style_id) // Load first face from the sorted list.
                {
                    auto& sorted_list = sorted_face_list[style_id];
                    for (auto& bare_face_rec : sorted_list)
                    {
                        if (bare_face_rec.bare_face_ptr->valid && bare_face_rec.load_from_file(fcache, family_ref, style_id))
                        {
                            break; // Load only the first available face (lazy).
                        }
                    }
                };
                get(font_style::regular    );
                get(font_style::italic     );
                get(font_style::bold       );
                get(font_style::bold_italic);
                //todo ?Get all localized family names for the font family, indexed by locale name
                font_name = family_ref.family_name;
                auto& sorted_list = sorted_face_list[font_style::regular];
                if (sorted_list.size() && sorted_list.front().fthb_pair_cache[0].fthb_pair)
                {
                    auto& regular_face_rec = sorted_list.front();
                    auto& regular_faceinst = regular_face_rec.fthb_pair_cache[0].fthb_pair->ft_face;
                    auto ascender               = (fp32)regular_faceinst->ascender;
                    auto descender              = (fp32)-regular_faceinst->descender; // DWrite has positive descender, ft - negative.
                    auto lineGap                = (fp32)regular_face_rec.bare_face_ptr->lineGap;
                    auto underline_thickness    = (fp32)regular_faceinst->underline_thickness;
                    auto underline_position     = (fp32)regular_faceinst->underline_position;
                    auto strikethroughPosition  = (fp32)regular_face_rec.bare_face_ptr->strikethroughPosition;
                    auto strikethroughThickness = (fp32)regular_face_rec.bare_face_ptr->strikethroughThickness;
                    auto capHeight              = (fp32)regular_face_rec.bare_face_ptr->capHeight;
                    auto xHeight                = (si32)regular_face_rec.bare_face_ptr->xHeight;
                    base_underline = { underline_position, underline_thickness };
                    base_strikeout = { strikethroughPosition, strikethroughThickness };
                    base_overline  = { std::min(ascender, capHeight - underline_position), underline_thickness };
                    base_emheight  = regular_face_rec.bare_face_ptr->units_per_EM;
                    base_x_height  = std::max(1, xHeight);
                    base_ascent    = std::max(1.f, ascender  + lineGap / 2.0f);
                    base_descent   = std::max(1.f, descender + lineGap / 2.0f);
                    color          = regular_face_rec.bare_face_ptr->is_color;
                    monospaced     = regular_face_rec.bare_face_ptr->is_monospaced;
                    facesize.y     = std::max(2.f, ascender + descender + lineGap);
                    facesize.x     = facesize.y / 2.f;
                    // Take metrics for "x" or ".notdef" in case of missing 'x'. Note: ".notdef" is double sized ("x" is narrow) in CJK fonts.
                    //auto code_point = ui32{ 'x' };
                    // Test W for monospaced and test U for proportional font.
                    auto code_point = monospaced ? 'W' : 'U'; // U is approximately half an emoji square in the Segoe Emoji font. W and M may be cut in size. This is a compromise for proportional fonts. Otherwise, emoji become too small.
                    if (fonts::load_char_metrics(regular_faceinst, code_point))
                    {
                        auto& glyph_metrics = regular_faceinst->glyph->metrics;
                        if (glyph_metrics.horiAdvance)
                        {
                            facesize.x = (fp32)glyph_metrics.horiAdvance;
                        }
                    }
                    ratio = facesize.x / facesize.y;
                }
            }
            void load_synth_face(twod /*cellsz*/)
            {
                //todo
            }
            void get_common_widths(bool& proportional, ui32& normal_width, ui32& italic_width)
            {
                auto advanceWidths = std::array<ui32, font_style::count>{};
                auto widths = std::array<ui32, font_style::count>{};
                for (auto style_id : { font_style::regular, font_style::italic })
                {
                    auto& sorted_list  = sorted_face_list[style_id];
                    if (sorted_list.size() && sorted_list.front().fthb_pair_cache[0].fthb_pair)
                    {
                        auto& faceinst = sorted_list.front().fthb_pair_cache[0].fthb_pair->ft_face;
                        if (fonts::load_char_metrics(faceinst, utfx{'M'}))
                        {
                            auto& glyph_metrics = faceinst->glyph->metrics;
                            if (glyph_metrics.horiAdvance)
                            {
                                advanceWidths[style_id] = (ui32)glyph_metrics.horiAdvance;
                                widths[style_id] = (ui32)(glyph_metrics.horiBearingX + glyph_metrics.width);
                            }
                        }
                    }
                }
                proportional = advanceWidths[font_style::regular] != (ui32)facesize.x;
                normal_width = widths[font_style::regular];
                italic_width = widths[font_style::italic];
            }
            void recalc_metrics(twod& cellsize, bool isbase)
            {
                //log("ft: font_name=", font_name, "\tcellsize=", cellsize, "\tbase_ascent=", base_ascent,
                //    "\tbase_descent=", base_descent, "\tbase_x_height=", base_x_height,
                //    "\tbase_emheight=", base_emheight, "\tfacesize=", facesize);
                auto k0 = cellsize.y / facesize.y;
                auto b0 = base_ascent * k0;
                auto b_f = std::floor(b0);
                auto b_c = std::ceil(b0);
                auto asc_f = b_f;
                auto asc_c = b_c;
                auto des_f = cellsize.y - b_f;
                auto des_c = cellsize.y - b_c;
                auto k1_f = asc_f / base_ascent;
                auto k2_f = des_f / base_descent;
                auto k1_c = asc_c / base_ascent;
                auto k2_c = des_c / base_descent;
                auto m1 = std::max(k1_f, k2_f);
                auto m2 = std::max(k1_c, k2_c);
                auto b2 = fp32{};
                auto transform = fp32{};
                auto transform_letters = fp32{};
                if (m1 < m2)
                {
                    transform = m1;
                    b2 = b_f;
                }
                else
                {
                    transform = m2;
                    b2 = b_c;
                }
                auto base_line = fp2d{ 0.f, b2 };
                if (isbase)
                {
                    auto mx = facesize.x * transform;
                    auto dx = std::ceil(mx) - 1.f; // Grid fitting can move the glyph back more than 1px.
                    cellsize.x = std::max(1, (si32)dx);
                    transform_letters = std::min(transform, cellsize.x / facesize.x); // Respect letter width.
                }
                else
                {
                    transform = std::min(transform, cellsize.x / facesize.x);
                    transform_letters = transform;
                }
                transform_letters = std::floor(base_x_height * transform_letters) / base_x_height; // Respect x-height.
                auto em_height = base_emheight * transform;
                auto em_height_letters = base_emheight * transform_letters;
                auto actual_sz = facesize * transform;
                //todo revise/optimize
                auto baseline_y = (si32)base_line.y;
                auto underline2 = twod{ std::clamp(baseline_y - (si32)std::round(base_underline.x * transform), 0, cellsize.y - 1), std::max(1, (si32)std::round(base_underline.y * transform)) };
                auto strikeout2 = twod{ std::clamp(baseline_y - (si32)std::round(base_strikeout.x * transform), 0, cellsize.y - 1), std::max(1, (si32)std::round(base_strikeout.y * transform)) };
                auto overline2 =  twod{ std::clamp(baseline_y - (si32)std::round(base_overline.x  * transform), 0, cellsize.y - 1), std::max(1, (si32)std::round(base_overline.y  * transform)) };
                auto vertpos = underline2.x;
                auto bheight = underline2.y;
                auto between = std::max(1, (bheight + 1) / 2);
                auto vtcoor2 = vertpos + bheight + between;
                auto oversize = vtcoor2 + bheight - cellsize.y;
                if (oversize > 0)
                {
                    vertpos -= oversize;
                    auto overpos = vertpos - (baseline_y + 1);
                    if (overpos < between)
                    {
                        auto half = overpos / 2;
                        if (half > 0) // Set equal distance between baseline/underline and line1/line2.
                        {
                            vertpos = baseline_y + 1 + half;
                            between = half;
                        }
                        else
                        {
                            vertpos = baseline_y + 2;
                            between = 1;
                            bheight = cellsize.y - vertpos - between;
                                 if (bheight >= 3) bheight /= 2;
                            else if (bheight == 2) bheight--;
                            else if (bheight == 1) vertpos--;
                            else
                            {
                                between = 0;
                                bheight = cellsize.y - vertpos;
                                if (bheight == 1) vertpos--;
                                else
                                {
                                    vertpos = std::min(vertpos - 1, underline2.x);
                                    bheight = 0;
                                }
                            }
                        }
                    }
                }
                auto doubline3 = rect{{ 0, vertpos }, { cellsize.x, std::max(1, between + bheight * 2) }};
                auto underline3 = rect{{ 0, underline2.x }, { cellsize.x, std::max(1, bheight) }};
                auto strikeout3 = rect{{ 0, strikeout2.x }, { cellsize.x, strikeout2.y }};
                auto od = overline2.y - underline3.size.y;
                auto overline3 = rect{{ 0, overline2.x + od }, underline3.size };
                auto dashpad_l = underline3.size.y;
                auto dashpad_r = underline3.size.y;
                auto dashpad_s = cellsize.x - dashpad_l * 2;
                if (dashpad_s < 1)
                {
                    dashpad_l = 1;
                    dashpad_s = std::max(1, cellsize.x - dashpad_l);
                    dashpad_r = std::max(0, cellsize.x - dashpad_l - dashpad_s);
                    dashpad_l = std::max(0, cellsize.x - dashpad_r - dashpad_s);
                }
                auto dashline3 = rect{{ dashpad_l, underline2.x }, { dashpad_s, underline3.size.y }};
                //log("  ft: font_name=", font_name, "\tasc=", base_ascent, "\tdes=", base_descent, "\tem=", base_emheight, "\tbasline=", b2, "\tdy=", transform, "\tk0=", k0, "\tm1=", m1, "\tm2=", m2);
                for (auto& sorted_list : sorted_face_list) if (sorted_list.size())
                {
                    auto& f = sorted_list.front();
                    f.base_line = base_line;
                    f.underline = underline3;
                    f.strikeout = strikeout3;
                    f.overline = overline3;
                    f.dashline = dashline3;
                    auto r1 = doubline3;
                    r1.size.y = underline3.size.y;
                    auto r2 = r1;
                    r2.coor.y += doubline3.size.y - r2.size.y;
                    f.doubline1 = r1;
                    f.doubline2 = r2;
                    f.wavyline = doubline3;
                }
                for (auto s : { font_style::regular, font_style::bold }) if (sorted_face_list[s].size())
                {
                    auto& f = sorted_face_list[s].front();
                    f.transform = transform;
                    f.em_height = em_height;
                    f.actual_sz = actual_sz;
                    f.transform_letters = transform_letters;
                    f.em_height_letters = em_height_letters;
                }
                // Detect right bearing delta for italics.
                auto proportional = bool{};
                auto normal_width = ui32{};
                auto italic_width = ui32{};
                get_common_widths(proportional, normal_width, italic_width);
                auto w = proportional && normal_width ? (fp32)normal_width : facesize.x;
                auto italic_w = w + (italic_width - normal_width);
                auto k = italic_w ? w / italic_w : 1.f;
                transform *= k;
                em_height *= k;
                transform_letters = std::floor(base_x_height * transform) / base_x_height; // Respect x-height.
                em_height_letters = base_emheight * transform_letters;
                actual_sz *= k;
                for (auto s : { font_style::italic, font_style::bold_italic }) if (sorted_face_list[s].size())
                {
                    auto& f = sorted_face_list[s].front();
                    f.transform = transform;
                    f.em_height = em_height;
                    f.actual_sz = actual_sz;
                    f.transform_letters = transform_letters;
                    f.em_height_letters = em_height_letters;
                }
            }
            auto& select_font_face(si32 style_id)
            {
                auto& sorted_list = sorted_face_list[style_id];
                auto inst_face = std::reference_wrapper{ sorted_list.front() };
                for (auto& bare_face_rec : sorted_list)
                {
                    if (bare_face_rec.bare_face_ptr->valid)
                    if (bare_face_rec.fthb_pair_cache[0].fthb_pair || bare_face_rec.load_from_file(fcache, family_ref, style_id))
                    {
                        inst_face = bare_face_rec;
                        break;
                    }
                }
                return inst_face.get();
            }
            auto& select_font_face(std::span<const utfx> codepoints, si32 style_id)
            {
                auto& sorted_list = sorted_face_list[style_id];
                auto inst_face = std::reference_wrapper{ sorted_list.front() };
                for (auto& bare_face_rec : sorted_list)
                {
                    if (bare_face_rec.bare_face_ptr->valid && fonts::hittest(bare_face_rec.bare_face_ptr->unicode_ranges, codepoints))
                    {
                        if (bare_face_rec.fthb_pair_cache[0].fthb_pair || bare_face_rec.load_from_file(fcache, family_ref, style_id))
                        {
                            inst_face = bare_face_rec;
                            break;
                        }
                    }
                }
                return inst_face.get();
            }
        };
        struct shaper
        {
            struct step_t
            {
                ui32 index;
                fp32 width;
                fp2d align;
                si32 color;
                rect b_box; // Bounding box in pixels.
            };

            fonts&              fcache;
            hb_font_t*          hb_font{};
            FT_Face             ft_face{};
            hb_buffer_t*        hb_buffer;
            ui32                glyf_count{};
            sptr<bare_face_t>   bare_face_ptr;
            std::vector<step_t> glyphs;
            si32                colored{};

            shaper(fonts& fcache)
                : fcache{ fcache },
                  hb_buffer{ ::hb_buffer_create() }
            {
                ::hb_buffer_set_language(hb_buffer, fcache.os_locale);
            }
            ~shaper()
            {
                ::hb_buffer_destroy(hb_buffer);
            }

            auto generate_glyph_run(std::vector<utfx>& codepoints, auto script, bool is_rtl, fp32 transform, bool is_monospaced, fp32 grid_step)
            {
                ::hb_buffer_add_codepoints(hb_buffer, codepoints.data(), (si32)codepoints.size(), 0, (si32)codepoints.size());
                ::hb_buffer_set_direction(hb_buffer, is_rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
                ::hb_buffer_set_script(hb_buffer, script);
                ::hb_shape(hb_font, hb_buffer, nullptr, 0);
                auto info = ::hb_buffer_get_glyph_infos(hb_buffer, &glyf_count);
                auto pos  = ::hb_buffer_get_glyph_positions(hb_buffer, &glyf_count);
                glyphs.resize(glyf_count);
                for (auto i = 0u; i < glyf_count; i++)
                {
                    auto& glyph = glyphs[i];
                    glyph.index = info[i].codepoint;
                    glyph.width = pos[i].x_advance / 64.0f;                             // 26.6 format.
                    glyph.align = { pos[i].x_offset / 64.0f, pos[i].y_offset / 64.0f }; //
                }
                ::hb_buffer_clear_contents(hb_buffer);
                auto length = 0.0f;
                if (is_monospaced)
                {
                    for (auto& glyph : glyphs)
                    {
                        auto& w = glyph.width;
                        if (w) w = grid_step; // Fit to our grid.
                        length += w;
                    }
                }
                else // Render glyphs as is.
                {
                    auto revpad = 0.0f;
                    auto penpos = 0.0f;
                    for (auto& glyph : glyphs)
                    {
                        if (FT_Err_Ok == ::FT_Load_Glyph(ft_face, glyph.index, FT_LOAD_NO_SCALE))
                        {
                            auto& m = ft_face->glyph->metrics;
                            auto w = (fp32)m.horiAdvance;
                            auto r = (fp32)m.horiBearingX;
                            auto f = w - (r + (fp32)m.width);
                            if (is_rtl) std::swap(f, r);
                            auto fwd_bearing = (w - f) * transform;
                            auto rev_bearing = -r * transform;
                            auto glyphpos = penpos + glyph.align.x; // advanceOffset
                            revpad = std::min(revpad, glyphpos - rev_bearing);
                            length = std::max(length, glyphpos + fwd_bearing);
                        }
                        penpos += glyph.width;
                    }
                    length = std::max({ length, penpos, penpos - revpad });
                }
                return length;
            }
        };

        static bool hittest_codepoint(std::unordered_map<si32, std::bitset<256>> const& unicode_ranges, utfx codepoint)
        {
            auto block = codepoint / 256;
            auto point = codepoint % 256;
            auto exist = faux;
            if (auto iter = unicode_ranges.find(block); iter != unicode_ranges.end())
            {
                exist = iter->second.test(point);
            }
            return exist;
        }
        static bool hittest(std::unordered_map<si32, std::bitset<256>> const& unicode_ranges, std::span<const utfx> codepoints)
        {
            for (auto codepoint : codepoints)
            {
                if (codepoint != 0x200B) // Exclude ZWSP.
                if (!fonts::hittest_codepoint(unicode_ranges, codepoint))
                {
                    return faux;
                }
            }
            return true;
        }
        static auto make_ft_library()
        {
            auto library = (FT_Library)nullptr;
            if (FT_Err_Ok != ::FT_Init_FreeType(&library))
            {
                log("%%Could not initialize FreeType library", prompt::gui);
            }
            return ft_library_sptr(library, [](auto l){ if (l) ::FT_Done_FreeType(l); });
        }
        static bool load_char_metrics(FT_Face face, utfx cp)
        {
            auto idx = ::FT_Get_Char_Index(face, cp);
            auto ok = idx > 0 && FT_Err_Ok == ::FT_Load_Glyph(face, idx, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING); // FT_LOAD_NO_SCALE: use raw Font Units, FT_LOAD_NO_HINTING: eliminate the influence of hinting on geometry.
            return ok;
        }
        static auto has_sfnt_table(FT_Face face, ui32 tag)
        {
            auto l = 0ul;
            return FT_Err_Ok == ::FT_Load_Sfnt_Table(face, tag, 0, nullptr, &l);
        };
        static auto get_char_height(FT_Face face, utfx cp, auto& char_height, auto default_height)
        {
            if (fonts::load_char_metrics(face, cp))
            {
                auto tmp_value = face->glyph->metrics.horiBearingY;
                char_height = (std::remove_reference_t<decltype(char_height)>)tmp_value;
            }
            else
            {
                auto tmp_value = default_height;
                char_height = (std::remove_reference_t<decltype(char_height)>)tmp_value;
            }
        }
        static auto is_valid(FT_Face face)
        {
            struct
            {
                si32 is_color;
                bool is_valid;
            } r{};
            auto width = face->bbox.xMax - face->bbox.xMin;
            auto height = face->bbox.yMax - face->bbox.yMin;
            auto invalid = face->num_glyphs <= 0 || face->num_glyphs > 65535
                        || face->units_per_EM < 16 || face->units_per_EM > 16384
                        || width <= 0 || height <= 0
                        || width > face->units_per_EM * 10 || height > face->units_per_EM * 10
                        || face->height <= 0
                        || face->ascender <= face->descender
                        || face->max_advance_width <= 0;
            if (!invalid)
            {
                auto has_outlines = FT_IS_SCALABLE(face);
                auto has_colr = fonts::has_sfnt_table(face, FT_MAKE_TAG('C', 'O', 'L', 'R'));
                auto has_cpal = fonts::has_sfnt_table(face, FT_MAKE_TAG('C', 'P', 'A', 'L'));
                auto has_svg  = fonts::has_sfnt_table(face, FT_MAKE_TAG('S', 'V', 'G', ' '));
                r.is_color = has_svg ? fonts::color_type::svg : (has_colr && has_cpal) ? fonts::color_type::colr : fonts::color_type::mono;
                r.is_valid = r.is_color || has_outlines;
            }
            return r;
        }

        void set_cellsz(si32 cell_height)
        {
            cellsize = { 1, std::clamp(cell_height, 2, 256) };
            auto base_font = true;
            for (auto& f : font_fallback)
            {
                f.recalc_metrics(cellsize, std::exchange(base_font, faux));
            }
            if (font_fallback.size()) // Keep the same *line positions for all fonts.
            if (auto& sorted_list = font_fallback.front().sorted_face_list[font_style::regular]; sorted_list.size())
            {
                auto& f = sorted_list.front();
                underline = f.underline;
                strikeout = f.strikeout;
                doubline1 = f.doubline1;
                doubline2 = f.doubline2;
                overline  = f.overline;
                dashline  = f.dashline;
                wavyline  = f.wavyline;
                //todo implement it via realtime request (for remotes)
                //os::dtvt::fontnm = fallback.front().font_name;
                //os::dtvt::fontsz = cellsize;
            }
            //log("%%Set cell size: ", prompt::gui, cellsize);
        }
        void set_fonts(std::list<text>& family_names, cfg_t::axis_vals_t& font_axes, bool fresh = true)
        {
            primary_axes = font_axes;
            set_fonts(family_names, fresh);
        }
        void set_fonts(std::list<text>& family_names, bool fresh = true)
        {
            families = family_names;
            font_fallback.clear();
            if (!fresh) // Clear the "loaded" and "fixed" flags.
            {
                for (font_family_t& family_rec : font_index)
                {
                    family_rec.is_sorted = faux;
                    family_rec.is_fixed = faux;
                }
            }
            //todo reinit synthetic_font.
            //todo font_fallback.emplace_back(*this, synth_family, cellsize);
            for (auto& family_utf8 : family_names) // Sort faces in families.
            {
                auto iter = font_map.find(family_utf8);
                if (iter != font_map.end())
                {
                    auto& family_rec = iter->second;
                    if (!family_rec.is_sorted) // Skip duplicates.
                    {
                        font_fallback.emplace_back(*this, family_rec);
                        family_rec.is_sorted = true;
                        family_rec.is_fixed = true;
                    }
                }
                else
                {
                    log("%%Font '%fontname%' is not found in the system or invalid", prompt::gui, family_utf8);
                }
            }
        }
        auto& find_family(std::span<const utfx> codepoints, bool force_mono = faux)
        {
            for (auto& f : font_fallback) if ( f.family_ref.first_class() && fonts::hittest(f.family_ref.unicode_ranges, codepoints)) return f;
            for (auto& f : font_fallback) if (!f.family_ref.first_class() && fonts::hittest(f.family_ref.unicode_ranges, codepoints)) return f;
            auto try_font = [&](font_family_t& family_rec, bool test)
            {
                auto hit = !test || fonts::hittest(family_rec.unicode_ranges, codepoints);
                if (hit)
                {
                    auto is_primary = font_fallback.empty();
                    //todo auto is_primary = font_fallback.size() == 1; // Only synthetic glyphs are present.
                    font_fallback.emplace_back(*this, family_rec, cellsize, is_primary);
                    family_rec.is_sorted = true;
                }
                return hit;
            };
            if (force_mono) for (font_family_t& family_rec : font_index)
            {
                if (family_rec.is_monospaced && !family_rec.is_invalid && !family_rec.is_sorted && try_font(family_rec, true))
                {
                    return font_fallback.back();
                }
            }
            else for (font_family_t& family_rec : font_index)
            {
                if (!family_rec.is_invalid && !family_rec.is_sorted && try_font(family_rec, true))
                {
                    return font_fallback.back();
                }
            }
            //todo return font_fallback.back();
            //todo drop: This never happens when synthetic glyphs are present.
            if (font_fallback.size())
            {
                return font_fallback.back();
            }
            for (font_family_t& family_rec : font_index) // Take the first font found in the system if no fonts loaded yet.
            {
                if (!family_rec.is_invalid && try_font(family_rec, faux))
                {
                    return font_fallback.back();
                }
            }
            log("%%No fonts found in the system", prompt::gui);
            initialized = faux;
            static auto empty_fr = font_family_t{};
            static auto empty_ff = font_face_t{ *this, empty_fr };
            return empty_ff;
        }
        void log_fonts(bool show_ranges = faux)
        {
            // map:                         FAMILY_NAME1                           |          FAMILY_NAME2
            // map:        WIDTH_CLASS 75%       |           WIDTH_CLASS 100%      |          WIDTH_CLASS 100%
            // [2]:  NORMAL     |     ITALIC     |     NORMAL     |     ITALIC     |    NORMAL     |     ITALIC
            // vec:  fnt400     |     fnt400     |     fnt400     |     fnt400     |    fnt400     |     fnt400
            //       fnt700     |     fnt700     |     fnt700     |     fnt700     |    fnt700     |     fnt700
            //
            // font_map:
            //   family_name : .file_stamp
            //                 .is_monospaced
            //                 .is_color
            //                 .unicode_ranges[block]
            //                 .fonts[width_class] : .normal : vec<bare_face_t>
            //                                       .italic : vec<bare_face_t>
            struct width_group_t
            {
                std::vector<sptr<bare_face_t>> normal;
                std::vector<sptr<bare_face_t>> italic;
            };

            log<faux>("\x1b_lua: align_mode=terminal.LineAlignMode(); terminal.LineAlignMode(2)\x1b\\");
            log<faux>("\x1b_lua: wrap_mode=terminal.LineWrapMode(); terminal.LineWrapMode(0)\x1b\\");
            log<faux>("\x1b_lua: code_page=terminal.CodePage(); terminal.CodePage(65001)\x1b\\");
            auto chars = text(4096, '\0');
            auto width_groups = std::map<si32, width_group_t>{}; // Ordered map of <width_class_id, width_group_t<vec<normal>, vec<italic>>>
            for (auto& family_rec_ref : font_index)
            {
                auto& family_rec = family_rec_ref.get();
                auto& family_name = family_rec.family_name;
                log("\n%is_monospaced% \x1b[7m %name% \x1b[m%is_color% ", family_rec.is_monospaced ? " \x1b[92mmonospaced\x1b[m" : "           ", family_name,
                                                                          family_rec.is_color      ? " \x1b[92mcolor\x1b[m     " : "           ");
                for (auto& bare_face_rec : family_rec.bare_face_list) // Split by width class and then by normal/italic.
                {
                    auto& rec = *(bare_face_rec.bare_face_ptr);
                    auto& width_group = width_groups[rec.get_width_class_id()];
                    auto& dest_bucket = rec.is_italic ? width_group.italic : width_group.normal;
                    dest_bucket.push_back(bare_face_rec.bare_face_ptr);
                }
                for (auto& [width_class_id, width_group] : width_groups)
                {
                    auto max_stylename = std::array<size_t, 2>{};
                    auto max_file_name = std::array<size_t, 2>{};
                    auto max_file_path = std::array<size_t, 2>{};
                    auto max_weightstr = std::array<size_t, 2>{};
                    for (auto type : { faux, true })
                    {
                        auto& rec_list = type ? width_group.italic : width_group.normal;
                        for (auto& rec_ptr : rec_list)
                        {
                            auto& rec = *rec_ptr;
                            max_weightstr[type] = std::max(max_weightstr[type], rec.get_weight_str().size());
                            max_stylename[type] = std::max(max_stylename[type], rec.get_style_str().size());
                            max_file_path[type] = std::max(max_file_path[type], rec.file_path.parent_path().generic_string().size());
                            max_file_name[type] = std::max(max_file_name[type], rec.file_path.filename().generic_string().size());
                        }
                    }
                    auto stamp_len = 28;
                    //              "stamp_len [max_file_path] max_file_name max_stylename  max_weightstr "|" max_weightstr  max_stylename max_file_name [max_file_path] stamp_len"
                    auto left_side = stamp_len + 2 + max_file_path[0] + 2 + max_file_name[0] + 1 + max_stylename[0] + 2 + max_weightstr[0] + 1;
                    auto rght_side = stamp_len + 2 + max_file_path[1] + 2 + max_file_name[1] + 1 + max_stylename[1] + 2 + max_weightstr[1] + 1;
                    auto max_side = std::max(left_side, rght_side);
                    auto mount = text(2 * max_side + 1, ' ') + "\r";
                    auto pad = text(max_side - left_side, ' ');
                    auto ratio = [&]
                    {
                        auto& rec = *(width_group.normal.size() ? width_group.normal.front() : width_group.italic.front());
                        auto r = rec.max_advance_width / fp32(rec.ascender - rec.descender + rec.lineGap);
                        return r;
                    };
                    log("\x1b[33mFont Width: %stretch_value%\x1b[m", bare_face_t::get_width_class_str(width_class_id));
                    if (family_rec.is_monospaced)
                    {
                        log("cell ratio (w/h): %ratio%", ratio());
                    }
                    auto iter_normal = width_group.normal.begin();
                    auto iter_italic = width_group.italic.begin();
                    auto weight_word = "Weight "sv;
                    auto letterindex = 0_sz;
                    auto get_weight_next_char = [&]{ return utf::fprint("\x1b[7m%W%\x1b[27m", weight_word[std::min(weight_word.size() - 1, letterindex++)]); };
                    log("\x1b[4m Normal \x1b[24m%W%\x1b[4m Italic \x1b[m", get_weight_next_char());
                    while (iter_normal != width_group.normal.end() || iter_italic != width_group.italic.end())
                    {
                        auto n0 = iter_normal != width_group.normal.end();
                        auto i0 = iter_italic != width_group.italic.end();
                        auto n = n0 && (!i0 || (*iter_italic)->weight_value >= (*iter_normal)->weight_value || (*iter_normal)->axes_map.find(cfg_t::ft_tag("wght")) != (*iter_normal)->axes_map.end());
                        auto i = i0 && (!n0 || (*iter_italic)->weight_value <= (*iter_normal)->weight_value || (*iter_italic)->axes_map.find(cfg_t::ft_tag("wght")) != (*iter_italic)->axes_map.end());
                        auto fn = utf::adjust(n ? utf::fprint("%stamp% [%dir%] %file%", (*iter_normal)->file_stamp, (*iter_normal)->file_path.parent_path().generic_string(), utf::adjust((*iter_normal)->file_path.filename().string(), max_file_name[0], ' ', true)) : "", stamp_len + 2 + max_file_path[0] + 2 + max_file_name[0], ' ', true);
                        auto fi = utf::adjust(i ? utf::fprint("%file% [%dir%] %stamp%", utf::adjust((*iter_italic)->file_path.filename().string(), max_file_name[1], ' '), (*iter_italic)->file_path.parent_path().generic_string(), (*iter_italic)->file_stamp)       : "", stamp_len + 2 + max_file_path[1] + 2 + max_file_name[1], ' ', faux);
                        auto sn = utf::adjust(n ? (*iter_normal)->get_style_str() : "", max_stylename[0], ' ', true);
                        auto si = utf::adjust(i ? (*iter_italic)->get_style_str() : "", max_stylename[1], ' ', faux);
                        log("%%%pad%%fn% %sn%  %normal_weight% %W% %italic_weight%  %si% %fi%", mount, pad,
                            fn, sn, utf::adjust(n ? (*iter_normal++)->get_weight_str() : "", max_weightstr[0], ' ', true),
                                    get_weight_next_char(),
                                    utf::adjust(i ? (*iter_italic++)->get_weight_str() : "", max_weightstr[1], ' ', faux), si, fi);
                    }
                    log("%%", get_weight_next_char());
                }
                width_groups.clear();
                if (!show_ranges) continue;
                log<faux>("\x1b_lua: terminal.LineAlignMode(0)\x1b\\"); // Set left alignment.
                log(" Unicode ranges:");
                auto& unicode_ranges = family_rec.unicode_ranges;
                //todo sort unicode_ranges
                for (auto& [block, bit_set]: unicode_ranges)
                {
                    auto first = block * 256;
                    auto last = first + 255;
                    chars.clear();
                    for (auto codepoint = first; codepoint <= last; codepoint++)
                    {
                        auto& char_props = netxs::unidata::select(codepoint);
                        if (bit_set.test(codepoint - first) && !char_props.is_cmd())
                        {
                            if (char_props.ucwidth != 2) chars += utf::matrix::stx;
                            auto dotted_circle = netxs::unidata::select(0x25CC);
                            if (dotted_circle.allied(char_props)) // Use dotted circle '◌' (U+25CC) as a placeholder for diacritics-like.
                            {
                                chars += "\u25CC";
                                utf::to_utf_from_code(codepoint, chars);
                            }
                            else // Show the characters as is.
                            {
                                utf::to_utf_from_code(codepoint, chars);
                            }
                            if (char_props.ucwidth != 2) chars += utf::matrix::vss<21>;
                        }
                        else
                        {
                            chars += "\x1b[31m・\x1b[m";
                        }
                    }
                    log("  %%-%%: %chars%", utf::to_hex(first).substr(2), utf::to_hex(last).substr(2), chars);
                }
                log<faux>("\x1b_lua: terminal.LineAlignMode(2)\x1b\\"); // Back to centered alignment.
            }
            log<faux>("\x1b_lua: terminal.LineAlignMode(align_mode)\x1b\\");
            log<faux>("\x1b_lua: terminal.LineWrapMode(wrap_mode)\x1b\\");
            log<faux>("\x1b_lua: terminal.CodePage(code_page)\x1b\\\n");
        }
        void init_fonts_for_svg_engine()
        {
            auto svg_fonts = std::to_array<std::pair<text, text>>({
            #if defined(_WIN32)
                { "sans-serif", "Arial"           },
                { "serif",      "Times New Roman" },
                { "monospace",  "Courier New"     },
            #else
                { "sans-serif", "DejaVu Sans"     },
                { "serif",      "DejaVu Serif"    },
                { "monospace",  "DejaVu Sans Mono"},
            #endif
                { "cursive",    "Comic Sans MS"   },
                { "fantasy",    "Impact"          },
            });
            auto register_svg_font = [](auto&& family, auto& def_face)
            {
                auto& f_regular     = def_face.select_font_face(font_style::regular    ).loaded_file->buffer;
                auto& f_italic      = def_face.select_font_face(font_style::italic     ).loaded_file->buffer;
                auto& f_bold        = def_face.select_font_face(font_style::bold       ).loaded_file->buffer;
                auto& f_bold_italic = def_face.select_font_face(font_style::bold_italic).loaded_file->buffer;
                ::lunasvg_add_font_face_from_data(family.c_str(), faux, faux, f_regular    .data(), f_regular    .size(), nullptr, nullptr);
                ::lunasvg_add_font_face_from_data(family.c_str(), faux, true, f_italic     .data(), f_italic     .size(), nullptr, nullptr);
                ::lunasvg_add_font_face_from_data(family.c_str(), true, faux, f_bold       .data(), f_bold       .size(), nullptr, nullptr);
                ::lunasvg_add_font_face_from_data(family.c_str(), true, true, f_bold_italic.data(), f_bold_italic.size(), nullptr, nullptr);
            };
            //todo auto& def_face = font_fallback.size() > 1 ? font_fallback[1] : font_fallback[0]/*synthetics only*/; // Register the fallback font (with empty family name).
            auto& def_face = font_fallback.front(); // Register the fallback font (with empty family name).
            register_svg_font(""s, def_face);
            svg_font_list.clear();
            for (auto& [alias, family_utf8] : svg_fonts) // Register generic font family list.
            {
                auto iter = font_map.find(family_utf8);
                if (iter != font_map.end())
                {
                    auto& family_rec = iter->second;
                    auto& face_inst = svg_font_list.emplace_back(*this, family_rec);
                    register_svg_font(family_utf8, face_inst);
                    register_svg_font(alias,       face_inst);
                }
            }
        }

        ft_library_sptr                                    ft_library;    // fonts: FreeType library instance.
        hb_language_t                                      os_locale;     // fonts: User locale.
        shaper                                             font_shaper;   // fonts: Font shaper.
        std::map<text, font_family_t>                      font_map;      // fonts: Map of available font families sorted by family name.
        std::vector<std::reference_wrapper<font_family_t>> font_index;    // fonts: Index of available font families ordered by filestamp.
        //todo font_family_t                                      synth_family;  // fonts: Synthetic glyphs.
        std::vector<font_face_t>                           font_fallback; // fonts: Fallback font list.
        std::vector<font_face_t>                           svg_font_list; // fonts: SVG library font list.
        utf::unordered_map<text, sptr<loaded_font_file_t>> loaded_files;  // fonts: Map of loaded font files by file paths (path <-> blob).
        cfg_t::axis_vals_t                                 primary_axes;  // fonts: Map of the primary font axes (4byte_axis_tag <-> values).
        std::list<text>                                    families;      // fonts: List of primary families.

        twod cellsize;  // fonts: Terminal cell size in pixels.
        rect underline; // fonts: Single underline rectangle block within the cell.
        rect doubline1; // fonts: The first line of the double underline: at the top of the rect.
        rect doubline2; // fonts: The second line of the double underline: at the bottom.
        rect strikeout; // fonts: Strikethrough rectangle block within the cell.
        rect overline;  // fonts: Overline rectangle block within the cell.
        rect dashline;  // fonts: Dashed underline rectangle block within the cell.
        rect wavyline;  // fonts: Wavy underline outer rectangle block within the cell.

        operator bool () const { return initialized; }

        fonts(std::list<text>& family_names, cfg_t::axis_vals_t& font_axes, si32 cell_height)
            : ft_library{ make_ft_library() },
               os_locale{ ::hb_language_from_string(os::env::get_locale().c_str(), -1) },
             font_shaper{ *this }
        {
            if (!ft_library)
            {
                initialized = faux;
                return;
            }
            //todo init synth_family
            #if defined(_WIN32)
                auto registered_fonts = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"sv;
                auto filter = [](auto& item)
                {
                    static auto user_font_dir   = os::env::get("LocalAppData") + "\\Microsoft\\Windows\\Fonts\\";
                    static auto system_font_dir = os::env::get("WINDIR") + "\\Fonts\\";
                    auto ok = item.type == REG_SZ && item.data.size();
                    if (ok)
                    {
                        if (item.data.front() != '\\' && !utf::check_any(item.data, ":")) // Convert to absolute path.
                        {
                            item.data = (item.hive == HKEY_CURRENT_USER ? user_font_dir : system_font_dir) + item.data;
                        }
                    }
                    return ok;
                };
                auto system_font_flow = os::nt::walk_registry(HKEY_CURRENT_USER,  registered_fonts, filter)
                                      | os::nt::walk_registry(HKEY_LOCAL_MACHINE, registered_fonts, filter);
            #else
                struct fontfile_item_t
                {
                    text path;
                    text name;
                    text data;
                };
                auto system_font_flow = std::vector<fontfile_item_t>{};
                auto search_paths = std::vector<os::fs::path>{ "/usr/share/fonts",
                                                               "/usr/local/share/fonts",
                                                               "/mnt/c/Windows/Fonts" }; // Check WSL.
                if (auto home_str = os::env::get("HOME"); home_str.size())
                {
                    search_paths.push_back(os::fs::path(home_str) / ".fonts");
                    search_paths.push_back(os::fs::path(home_str) / ".local/share/fonts");
                }
                auto is_font_supported = [](auto ext) { return ext == ".ttf" || ext == ".otf" || ext == ".ttc"; };
                for (auto& dir : search_paths)
                {
                    if (os::fs::exists(dir))
                    {
                        auto ec = std::error_code{};
                        for (auto& entry : os::fs::recursive_directory_iterator(dir, os::fs::directory_options::skip_permission_denied, ec))
                        {
                            if (entry.is_regular_file() && is_font_supported(entry.path().extension()))
                            {
                                system_font_flow.push_back({ .path = entry.path().parent_path().generic_string(),
                                                             .name = entry.path().stem().string(),
                                                             .data = entry.path().generic_string() });
                            }
                        }
                    }
                }
            #endif
            auto font_list = std::vector<sptr<bare_face_t>>{};
            for (auto& item : system_font_flow)
            {
                auto ec = std::error_code{};
                auto file_stamp = os::fs::last_write_time(item.data, ec);
                if (ec)
                {
                    log("%%Failed to get font file '%path%' modification time (error %ec%): %msg%", prompt::gui, item.data, ec.value(), os::get_system_error_message(ec.value()));
                }
                else
                {
                    auto face = FT_Face{};
                    auto index = 0;
                    while (FT_Err_Ok == ::FT_New_Face(ft_library.get(), item.data.c_str(), index++, &face)) // Read headers only (fast enough).
                    {
                        if (auto face_state = fonts::is_valid(face); face_state.is_valid)
                        if (auto os2 = (TT_OS2*)::FT_Get_Sfnt_Table(face, FT_SFNT_OS2)) // We need OS/2 metadata.
                        {
                            auto family = qiew{ face->family_name };
                            auto style  = qiew{ face->style_name };
                            auto rec_ptr = font_list.emplace_back(ptr::shared<bare_face_t>());
                            auto& rec = *rec_ptr;
                            rec.file_stamp             = file_stamp;
                            rec.file_path              = std::move(item.data);
                            rec.family_name            = family.str();
                            rec.style_name             = style.str();
                            rec.face_index             = face->face_index;
                            rec.face_flags             = face->face_flags;
                            rec.style_flags            = face->style_flags;
                            rec.num_glyphs             = face->num_glyphs;
                            rec.bbox                   = {{ face->bbox.xMin, face->bbox.yMin }, { face->bbox.xMax, face->bbox.yMax }};
                            rec.units_per_EM           = face->units_per_EM;
                            rec.ascender               = face->ascender;
                            rec.descender              = -face->descender;
                            rec.height                 = face->height;
                            rec.max_advance_width      = face->max_advance_width;
                            rec.max_advance_height     = face->max_advance_height;
                            rec.underline_position     = face->underline_position;
                            rec.underline_thickness    = face->underline_thickness;
                            rec.strikethroughPosition  = os2->yStrikeoutPosition;
                            rec.strikethroughThickness = os2->yStrikeoutSize;
                            rec.lineGap                = os2->sTypoLineGap;
                            rec.is_color               = face_state.is_color;
                            rec.valid                  = true;
                            rec.is_monospaced          = FT_IS_FIXED_WIDTH(face);
                            rec.weight_value           = os2->usWeightClass;
                            rec.stretch_value          = os2->usWidthClass;
                            rec.is_italic              = face->style_flags & FT_STYLE_FLAG_ITALIC;
                            auto amaster = (FT_MM_Var*)nullptr;
                            auto has_wdth = faux;
                            auto has_wght = faux;
                            auto has_ital = faux;
                            if (FT_Err_Ok == ::FT_Get_MM_Var(face, &amaster))
                            {
                                rec.is_variable_font = true;
                                for (auto i = 0u; i < amaster->num_axis; i++) // Axes count (weight, width, ital...)
                                {
                                    auto& axis = amaster->axis[i];
                                    auto axis_values = axis_rec_t{ axis.name, axis.def / 65536.0f, axis.minimum / 65536.0f, axis.maximum / 65536.0f };
                                    rec.axes_map.emplace(axis.tag, axis_values);
                                    switch (axis.tag)
                                    {
                                        case cfg_t::ft_tag("wdth"): has_wdth = true; rec.width_target  = axis_values; break;
                                        case cfg_t::ft_tag("wght"): has_wght = true; rec.weight_target = axis_values; break;
                                        case cfg_t::ft_tag("ital"): has_ital = true; rec.italic_target = axis_values; break;
                                    }
                                }
                                ::FT_Done_MM_Var(ft_library.get(), amaster);
                            }
                            // Bring basic parameters to a unified form - axes.
                            if (!has_wdth)
                            {
                                static constexpr auto stretch_lut = std::to_array<fp32>(
                                {
                                    50.0f,   // 1 Ultra-condensed 50%
                                    62.5f,   // 2 Extra-condensed 62.5%
                                    75.0f,   // 3 Condensed       75%
                                    87.5f,   // 4 Semi-condensed  87.5%
                                    100.0f,  // 5 Medium (Normal) 100%
                                    112.5f,  // 6 Semi-expanded   112.5%
                                    125.0f,  // 7 Expanded        125%
                                    150.0f,  // 8 Extra-expanded  150%
                                    200.0f,  // 9 Ultra-expanded  200%
                                });
                                auto wdth = stretch_lut[std::clamp(rec.stretch_value, 1, (si32)stretch_lut.size()) - 1];
                                auto axis_values = axis_rec_t{ "Width", wdth, wdth, wdth };
                                rec.axes_map.emplace(cfg_t::ft_tag("wdth"), axis_values);
                                rec.width_target = axis_values;
                            }
                            if (!has_wght)
                            {
                                auto wght = (fp32)rec.weight_value;
                                auto axis_values = axis_rec_t{ "Weight", wght, wght, wght };
                                rec.axes_map.emplace(cfg_t::ft_tag("wght"), axis_values);
                                rec.weight_target = axis_values;
                            }
                            if (!has_ital)
                            {
                                auto ital = (fp32)rec.is_italic;
                                auto axis_values = axis_rec_t{ "Italic", ital, ital, ital };
                                rec.axes_map.emplace(cfg_t::ft_tag("ital"), axis_values);
                                rec.italic_target = axis_values;
                            }
                            if (!(os2->fsSelection & 0x80) || os2->version == 0xFFFF) // fsSelection bit 7 (0x80): USE_TYPO_METRICS.
                            {
                                if (auto hhea = (TT_HoriHeader*)::FT_Get_Sfnt_Table(face, FT_SFNT_HHEA)) // Old Mac fonts that do not include an 'OS/2' table. In this case, the `version` field is always set to 0xFFFF.
                                {
                                    rec.lineGap = hhea->Line_Gap;
                                }
                            }
                            if (os2->version != 0xFFFF && os2->version >= 2)
                            {
                                rec.xHeight   = os2->sxHeight;
                                rec.capHeight = os2->sCapHeight;
                            }
                            if (rec.capHeight == 0) fonts::get_char_height(face, 'H', rec.capHeight, face->ascender);         // Arabic, emoji, web/windings have no capitals
                            if (rec.xHeight   == 0) fonts::get_char_height(face, 'x', rec.xHeight,   face->ascender * 2 / 3); // or latin letters.
                            // Fill supported unicode ranges.
                            auto glyph_index = FT_UInt{};
                            auto char_code = ::FT_Get_First_Char(face, &glyph_index);
                            if (!glyph_index) // There is no FT_ENCODING_UNICODE code page. Try to select ms symbol code page.
                            {
                                ::FT_Select_Charmap(face, FT_ENCODING_MS_SYMBOL);
                                char_code = ::FT_Get_First_Char(face, &glyph_index);
                                log("%%Try to select 'MS Symbol' code page for '%%' font.", prompt::gui, rec.file_path.generic_string());
                                if (glyph_index) rec.mssymbol_codepage = true;
                            }
                            if (glyph_index)
                            {
                                auto current_block = char_code / 256;
                                auto bit_set = rec.unicode_ranges.try_emplace(current_block).first;
                                bit_set->second.set(char_code % 256);
                                while ((char_code = ::FT_Get_Next_Char(face, char_code, &glyph_index)))
                                {
                                    auto next_block = char_code / 256;
                                    if (next_block != current_block)
                                    {
                                        current_block = next_block;
                                        bit_set = rec.unicode_ranges.try_emplace(current_block).first;
                                    }
                                    bit_set->second.set(char_code % 256);
                                }
                            }
                            else
                            {
                                log("%%Font '%%' has no FT_ENCODING_UNICODE code page.", prompt::gui, rec.file_path.generic_string());
                            }
                        }
                        ::FT_Done_Face(face);
                    }
                }
            }
            //std::ranges::sort(font_list, std::ranges::greater{}, &bare_face_t::stamp);
            //std::ranges::sort(font_list, [](auto& a, auto& b){ return std::tie(a.stamp, a.name) < std::tie(b.stamp, b.name); }); // With std::tie, sorting all fields is only possible in one direction.
            std::sort(font_list.begin(), font_list.end(), [](auto a_ptr, auto b_ptr)
            {
                //if (a.stamp == b.stamp) return a.family_name < b.family_name; // Sort desc by time then asc by family_name.
                //else                    return a.stamp > b.stamp;
                //if (a.family_name == b.family_name) return a.file_stamp > b.file_stamp; // Sort asc by family_name then desc by time.
                //else                                return a.family_name < b.family_name;
                auto& a = *a_ptr;
                auto& b = *b_ptr;
                if (a.family_name == b.family_name)
                {
                    if (a.weight_value == b.weight_value)
                    {
                        return a.file_stamp > b.file_stamp; // Sort desc by file_stamp.
                    }
                    else
                    {
                        return a.weight_value < b.weight_value; // Sort asc by family_name then asc by weight.
                    }
                }
                else
                {
                    return a.family_name < b.family_name;
                }
            });
            // first: is_color || is_monospaced.
            // then: file_stamp (descending).
            for (auto& rec_ptr : font_list)
            {
                auto& rec = *rec_ptr;
                auto& family_rec = font_map[rec.family_name];
                if (family_rec.file_stamp < rec.file_stamp) family_rec.file_stamp = rec.file_stamp; // Update time stamp.
                family_rec.is_monospaced |= rec.is_monospaced;
                if (rec.is_color > family_rec.is_color) family_rec.is_color = rec.is_color;
                for (auto& [block, bit_set] : rec.unicode_ranges)
                {
                    family_rec.unicode_ranges[block] |= bit_set;
                }
                //log("%stamp% \x1b[7m%name%\x1b[m \x1b[7m%style%\x1b[m", rec.file_stamp, rec.family_name, rec.style_name,
                //    //    "");
                //    "\n\trec.file_path              = ", rec.file_path.generic_string(),
                //    "\n\trec.face_index             = ", rec.face_index,
                //    "\n\trec.face_flags             = ", utf::to_bin(rec.face_flags),
                //    "\n\trec.style_flags            = ", rec.style_flags,
                //    "\n\trec.num_glyphs             = ", rec.num_glyphs,
                //    "\n\trec.bbox                   = ", rec.bbox,
                //    "\n\trec.units_per_EM           = ", rec.units_per_EM,
                //    "\n\trec.ascender               = ", rec.ascender,
                //    "\n\trec.descender              = ", rec.descender,
                //    "\n\trec.height                 = ", rec.height,
                //    "\n\trec.max_advance_width      = ", rec.max_advance_width,
                //    "\n\trec.max_advance_height     = ", rec.max_advance_height,
                //    "\n\trec.underline_position     = ", rec.underline_position,
                //    "\n\trec.underline_thickness    = ", rec.underline_thickness,
                //    "\n\trec.strikethroughPosition  = ", rec.strikethroughPosition,
                //    "\n\trec.strikethroughThickness = ", rec.strikethroughThickness,
                //    "\n\trec.xHeight                = ", rec.xHeight,
                //    "\n\trec.capHeight              = ", rec.capHeight,
                //    "\n\trec.lineGap                = ", rec.lineGap,
                //    "\n\trec.is_color               = ", rec.is_color,
                //    "\n\trec.weight_value           = ", rec.weight_value,
                //    "\n\trec.is_italic              = ", rec.is_italic,
                //    "\n\trec.is_monospaced          = ", rec.is_monospaced,
                //    "\n\trec.stretch_value          = ", rec.stretch_value,
                //        "");
                //    if (rec.is_variable_font)
                //    {
                //        log("\tVariable font with %% ax%es%:", rec.axes_map.size(), rec.axes_map.size() == 1 ? "is" : "es");
                //        for (auto& [tag, axis_rec] : rec.axes_map)
                //        {
                //            log("\t\t%name% %tag% %%-%%-%%", axis_rec.name, ft_untag(tag), axis_rec.min, axis_rec.def, axis_rec.max);
                //        }
                //    }
                //    //log("\x1b[7m%name%\x1b[m \x1b[7m%style%\x1b[m %pad% %glyphs% %file%", rec.family_name, rec.style_name, text(max_name - rec.family_name.size() - rec.style_name.size(), ' '),
                //    //    utf::adjust(utf::fprint("glyphs:%%", rec.num_glyphs), 15, ' '), rec.file_path.filename());
                family_rec.bare_face_list.push_back({ .bare_face_ptr = rec_ptr });
            }
            // Add square/nonsquare property.
            font_index.reserve(font_map.size());
            for (auto& [family_name, family_rec] : font_map)
            {
                family_rec.family_name = family_name;
                font_index.push_back(family_rec);
                if (auto& bare_face_ptr = family_rec.bare_face_list.front().bare_face_ptr)
                {
                    auto& rec = *(bare_face_ptr);
                    auto ratio = rec.max_advance_width / (fp32)(rec.ascender - rec.descender + rec.lineGap);
                    family_rec.non_square = ratio != 1.f;
                }
            }
            // Build ordered vec<ref<family>> by filestamp.
            //std::ranges::sort(font_index, std::ranges::greater{}, &font_family_t::file_stamp);
            std::sort(font_index.begin(), font_index.end(), [](font_family_t& a, font_family_t& b)
            {
                // Sort fonts by iscolor, monospaced, non_square then by file_date.
                auto a_class = (a.is_monospaced + a.is_color) * 2 + a.non_square;
                auto b_class = (b.is_monospaced + b.is_color) * 2 + b.non_square;
                if (a_class == b_class) return a.file_stamp > b.file_stamp;
                else                    return a_class > b_class;
            });
            //log_fonts(faux);
            set_fonts(family_names, font_axes);
            //todo
            //set_cellsz(cell_height);
            //init_fonts_for_svg_engine();
            //return;
            //todo drop:
            if (font_fallback.empty())
            {
                auto single_codepoint = std::to_array<utfx>({ 'A' });
                log(prompt::gui, "No fonts provided, fallback to the first available font");
                find_family(single_codepoint, true); // Take the first available font.
            }
            if (initialized)
            {
                set_cellsz(cell_height);
                init_fonts_for_svg_engine();
            }
        }
    };

    struct glyph
    {
        using irgb = netxs::irgb<fp32>;

        struct synthetic
        {
            static constexpr auto _counter = 1 + __COUNTER__;
            static constexpr auto wavyunderline = __COUNTER__ - _counter;
            //todo ???static constexpr auto block_element = __COUNTER__ - _counter;  // U+2580 - U+259F
        };

        using gmap = std::unordered_map<ui64, sprite>;

        std::pmr::unsynchronized_pool_resource buffer_pool; // glyph: Pool for temp buffers.
        std::pmr::monotonic_buffer_resource    mono_buffer; // glyph: Memory block for sprites.
        fonts&                                 fcache;      // glyph: Font cache.
        twod&                                  cellsz;      // glyph: Terminal cell size in pixels.
        bool                                   aamode;      // glyph: Enable AA.
        gmap                                   glyphs;      // glyph: Glyph map.
        std::vector<sprite>                    cgi_glyphs;  // glyph: Synthetic glyphs.
        std::vector<sprite>                    cgi_shadow;  // glyph: Synthetic shadow.
        std::vector<utfx>                      codepoints;  // glyph: Codepoint list for shaping.

        glyph(fonts& fcache, bool aamode)
            : fcache{ fcache },
              cellsz{ fcache.cellsize },
              aamode{ aamode }
        {
            if (fcache)
            {
                generate_glyphs();
                generate_shadow();
            }
        }

        // Generate shadow sprites.
        void generate_shadow()
        {
            using namespace ui::pro;
            auto block = rect{ dot_00, cellsz };
            cgi_shadow.reserve(256);
            auto width = cellsz.x;
            auto height = cellsz.y;
            auto shadow = shad{ 0.44f/*bias*/, 116.5f/*alfa*/, width, dot_00, dot_11, cell::shaders::full };
            auto l_area_1x1 = rect{{ -width, -height }, dot_00};
            auto r_area_1x1 = rect{{  width, -height }, dot_00};
            //todo unify/optimize
            for (auto i = 0; i < 256; i++)
            {
                auto& s = cgi_shadow.emplace_back(buffer_pool);
                s.area = block;
                s.type = sprite::alpha;
                s.bits.resize(netxs::udivupper(s.area.length(), sizeof(ui32)));
                auto raster = s.raster<byte>();
                auto matrix = i;
                // Left verticals.
                auto l = l_area_1x1;
                auto mid_bits = (matrix & ghost::x2y1) | (matrix & ghost::x2y3);
                if ((matrix & ghost::x1y1_x1y2_x1y3) == ghost::x1y1_x1y2_x1y3)
                {
                    l.size = { width, height * 3 };
                    matrix = (matrix & ~ghost::x1y1_x1y2_x1y3) | ((mid_bits & ghost::x1y1_x1y2_x1y3) << 1);
                }
                else if ((matrix & ghost::x1y1_x1y2) == ghost::x1y1_x1y2)
                {
                    l.size = { width, height * 2 };
                    matrix = (matrix & ~ghost::x1y1_x1y2) | ((mid_bits & ghost::x1y1_x1y2) << 1);
                }
                else if ((matrix & ghost::x1y2_x1y3) == ghost::x1y2_x1y3)
                {
                    l.coor.y += height;
                    l.size = { width, height * 2 };
                    matrix = (matrix & ~ghost::x1y2_x1y3) | ((mid_bits & ghost::x1y2_x1y3) << 1);
                }
                if (l)
                {
                    shadow.render(raster, raster.area(), l, cell::shaders::alphamix);
                }
                // Right verticals.
                auto r = r_area_1x1;
                if ((matrix & ghost::x3y1_x3y2_x3y3) == ghost::x3y1_x3y2_x3y3)
                {
                    r.size = { width, height * 3 };
                    matrix = (matrix & ~ghost::x3y1_x3y2_x3y3) | ((mid_bits & ghost::x3y1_x3y2_x3y3) >> 1);
                }
                else if ((matrix & ghost::x3y1_x3y2) == ghost::x3y1_x3y2)
                {
                    r.size = { width, height * 2 };
                    matrix = (matrix & ~ghost::x3y1_x3y2) | ((mid_bits & ghost::x3y1_x3y2) >> 1);
                }
                else if ((matrix & ghost::x3y2_x3y3) == ghost::x3y2_x3y3)
                {
                    r.coor.y += height;
                    r.size = { width, height * 2 };
                    matrix = (matrix & ~ghost::x3y2_x3y3) | ((mid_bits & ghost::x3y2_x3y3) >> 1);
                }
                if (r)
                {
                    shadow.render(raster, raster.area(), r, cell::shaders::alphamix);
                }
                // Top horizontals.
                auto t = l_area_1x1;
                if ((matrix & ghost::x1y1_x2y1_x3y1) == ghost::x1y1_x2y1_x3y1)
                {
                    t.size = { width * 3, height };
                }
                else if ((matrix & ghost::x1y1_x2y1) == ghost::x1y1_x2y1)
                {
                    t.size = { width * 2, height };
                }
                else if ((matrix & ghost::x2y1_x3y1) == ghost::x2y1_x3y1)
                {
                    t.size = { width * 2, height };
                    t.coor.x += width;
                }
                else if ((matrix & ghost::x1y1_x3y1) == ghost::x1y1_x3y1)
                {
                    t.size = { width, height };
                    auto t2 = t;
                    t.coor.x += width * 2;
                    shadow.render(raster, raster.area(), t2, cell::shaders::alphamix);
                }
                else if ((matrix & ghost::x1y1) == ghost::x1y1)
                {
                    t.size = { width, height };
                }
                else if ((matrix & ghost::x2y1) == ghost::x2y1)
                {
                    t.size = { width, height };
                    t.coor.x += width;
                }
                else if ((matrix & ghost::x3y1) == ghost::x3y1)
                {
                    t.size = { width, height };
                    t.coor.x += width * 2;
                }
                if (t)
                {
                    shadow.render(raster, raster.area(), t, cell::shaders::alphamix);
                }
                // Mid horizontals.
                auto m = l_area_1x1;
                m.coor.y += height;
                if ((matrix & ghost::x1y2) == ghost::x1y2)
                {
                    m.size = { width, height };
                    shadow.render(raster, raster.area(), m, cell::shaders::alphamix);
                }
                else if ((matrix & ghost::x3y2) == ghost::x3y2)
                {
                    m.size = { width, height };
                    m.coor.x += width * 2;
                    shadow.render(raster, raster.area(), m, cell::shaders::alphamix);
                }
                // Bottom horizontals.
                auto b = l_area_1x1;
                b.coor.y += height * 2;
                if ((matrix & ghost::x1y3_x2y3_x3y3) == ghost::x1y3_x2y3_x3y3)
                {
                    b.size = { width * 3, height };
                }
                else if ((matrix & ghost::x1y3_x2y3) == ghost::x1y3_x2y3)
                {
                    b.size = { width * 2, height };
                }
                else if ((matrix & ghost::x2y3_x3y3) == ghost::x2y3_x3y3)
                {
                    b.size = { width * 2, height };
                    b.coor.x += width;
                }
                else if ((matrix & ghost::x1y3_x3y3) == ghost::x1y3_x3y3)
                {
                    b.size = { width, height };
                    auto b2 = b;
                    b.coor.x += width * 2;
                    shadow.render(raster, raster.area(), b2, cell::shaders::alphamix);
                }
                else if ((matrix & ghost::x1y3) == ghost::x1y3)
                {
                    b.size = { width, height };
                }
                else if ((matrix & ghost::x2y3) == ghost::x2y3)
                {
                    b.size = { width, height };
                    b.coor.x += width;
                }
                else if ((matrix & ghost::x3y3) == ghost::x3y3)
                {
                    b.size = { width, height };
                    b.coor.x += width * 2;
                }
                if (b)
                {
                    shadow.render(raster, raster.area(), b, cell::shaders::alphamix);
                }
            }
        }
        void generate_wavy_underline(sprite& m)
        {
            auto block = fcache.wavyline;
            auto height = block.size.y;
            auto thick = fcache.underline.size.y;
            auto vsize = std::max(1, block.size.y - thick + 1) / 2.f; // Vertical space/amp for wave.
            auto y0 = block.coor.y + vsize;
            vsize *= 0.99f; // Make the wave amp a little smaller to aviod pixels get outside.
            auto fract = (thick * 3) & ~1; // &~1: To make it look better for small sizes.
            auto width = block.size.x + fract * 4; // Bump for texture sliding.
            auto k = 3.14f / 2.f / fract; // Align the fract with the sine period.
            block.size.x = 1;
            block.size.y = thick;
            auto c = byte{ 255 }; // Opaque alpha texture.
            m.area = {{ 0, block.coor.y }, { width, height }};
            m.type = sprite::alpha;
            m.bits.resize(netxs::udivupper(m.area.length(), sizeof(ui32)));
            auto raster = m.raster<byte>();
            while (block.coor.x < width)
            {
                for (auto x = 0; x < fract; x++) // Split the sine wave on four parts in order to keep absolute pixel symmetry.
                {
                    auto p = block;
                    p.coor.y = (si32)(y0 - std::sin(k * (x)) * vsize - 0.00001f); // -0.00001f: To move first pixel up (x=0).
                    netxs::onrect(raster, p, cell::shaders::full(c));
                    p.coor.x += fract;
                    p.coor.y = (si32)(y0 - std::sin(k * (fract - x)) * vsize - 0.00001f);
                    netxs::onrect(raster, p, cell::shaders::full(c));
                    p.coor.x += fract;
                    p.coor.y = (si32)(y0 + std::sin(k * (x)) * vsize + 0.00001f); // +0.00001f: To move first pixel down.
                    netxs::onrect(raster, p, cell::shaders::full(c));
                    p.coor.x += fract;
                    p.coor.y = (si32)(y0 + std::sin(k * (fract - x)) * vsize + 0.00001f);
                    netxs::onrect(raster, p, cell::shaders::full(c));
                    block.coor.x++;
                }
                block.coor.x += fract * 3;
            }
        }
        void generate_glyphs()
        {
            generate_wavy_underline(cgi_glyphs.emplace_back(buffer_pool));
            //todo Block Elements
            //auto c = (ui32)-1; // Opaque alpha texture (four 8-bit pixels: 255, 255, 255, 255).
            //auto generate_synth_char = [&](auto draw_proc)
            //{
            //    auto& m = cgi_glyphs.emplace_back(buffer_pool);
            //    m.type = sprite::alpha;
            //    draw_proc(m);
            //};
            //generate_synth_char([&](sprite& m) // U+2580   ▀   Upper half block
            //{
            //    m.area = { dot_00, { cellsz.x, std::max(1, cellsz.y / 2) }};
            //    m.bits.resize(netxs::udivupper(m.area.length(), sizeof(ui32)), c);
            //});
            //auto& u2581 = cgi_glyphs.emplace_back(buffer_pool); // U+2581   ▁   Lower one eighth block
            //auto& u2582 = cgi_glyphs.emplace_back(buffer_pool); // U+2582   ▂   Lower one quarter block
            //auto& u2583 = cgi_glyphs.emplace_back(buffer_pool); // U+2583   ▃   Lower three eighths block
            //generate_synth_char([&](sprite& m) // U+2584   ▄   Lower half block
            //{
            //    m.area = {{ 0, cellsz.y / 2 }, { cellsz.x, std::max(1, cellsz.y - cellsz.y / 2) }};
            //    m.bits.resize(netxs::udivupper(m.area.length(), sizeof(ui32)), c);
            //});
            //auto& u2585 = cgi_glyphs.emplace_back(buffer_pool); // U+2585   ▅   Lower five eighths block
            //auto& u2586 = cgi_glyphs.emplace_back(buffer_pool); // U+2586   ▆   Lower three quarters block
            //auto& u2587 = cgi_glyphs.emplace_back(buffer_pool); // U+2587   ▇   Lower seven eighths block
            //generate_synth_char([&](sprite& m) // U+2588   █   Full block
            //{
            //    m.area = { dot_00, cellsz };
            //    m.bits.resize(netxs::udivupper(m.area.length(), sizeof(ui32)), c);
            //});
            //auto& u2589 = cgi_glyphs.emplace_back(buffer_pool); // U+2589   ▉   Left seven eighths block
            //auto& u258A = cgi_glyphs.emplace_back(buffer_pool); // U+258A   ▊   Left three quarters block
            //auto& u258B = cgi_glyphs.emplace_back(buffer_pool); // U+258B   ▋   Left five eighths block
            //auto& u258C = cgi_glyphs.emplace_back(buffer_pool); // U+258C   ▌   Left half block
            //auto& u258D = cgi_glyphs.emplace_back(buffer_pool); // U+258D   ▍   Left three eighths block
            //auto& u258E = cgi_glyphs.emplace_back(buffer_pool); // U+258E   ▎   Left one quarter block
            //auto& u258F = cgi_glyphs.emplace_back(buffer_pool); // U+258F   ▏   Left one eighth block
            //auto& u2590 = cgi_glyphs.emplace_back(buffer_pool); // U+2590   ▐   Right half block
            //auto& u2591 = cgi_glyphs.emplace_back(buffer_pool); // U+2591   ░   Light shade
            //auto& u2592 = cgi_glyphs.emplace_back(buffer_pool); // U+2592   ▒   Medium shade
            //auto& u2593 = cgi_glyphs.emplace_back(buffer_pool); // U+2593   ▓   Dark shade
            //auto& u2594 = cgi_glyphs.emplace_back(buffer_pool); // U+2594   ▔   Upper one eighth block
            //auto& u2595 = cgi_glyphs.emplace_back(buffer_pool); // U+2595   ▕   Right one eighth block
            //auto& u2596 = cgi_glyphs.emplace_back(buffer_pool); // U+2596   ▖   Quadrant lower left
            //auto& u2597 = cgi_glyphs.emplace_back(buffer_pool); // U+2597   ▗   Quadrant lower right
            //auto& u2598 = cgi_glyphs.emplace_back(buffer_pool); // U+2598   ▘   Quadrant upper left
            //auto& u2599 = cgi_glyphs.emplace_back(buffer_pool); // U+2599   ▙   Quadrant upper left and lower left and lower right
            //auto& u259A = cgi_glyphs.emplace_back(buffer_pool); // U+259A   ▚   Quadrant upper left and lower right
            //auto& u259B = cgi_glyphs.emplace_back(buffer_pool); // U+259B   ▛   Quadrant upper left and upper right and lower left
            //auto& u259C = cgi_glyphs.emplace_back(buffer_pool); // U+259C   ▜   Quadrant upper left and upper right and lower right
            //auto& u259D = cgi_glyphs.emplace_back(buffer_pool); // U+259D   ▝   Quadrant upper right
            //auto& u259E = cgi_glyphs.emplace_back(buffer_pool); // U+259E   ▞   Quadrant upper right and lower left
            //auto& u259F = cgi_glyphs.emplace_back(buffer_pool); // U+259F   ▟   Quadrant upper right and lower left and lower right
        }
        void reset()
        {
            glyphs.clear();
            cgi_glyphs.clear();
            cgi_shadow.clear();
            mono_buffer.release();
            generate_glyphs();
            generate_shadow();
            reset_cached_rasters();
        }
        void reset_cached_rasters()
        {
            auto images = cell::images(); // Lock.
            for (auto image_ptr : images) // Iterate over 65536 ptrs.
            {
                if (image_ptr)
                {
                    image_ptr->rasters_reset();
                }
            }
        }
        void draw_layer_to_canvas(auto& canvas, FT_GlyphSlot slot, fp2d pen, fp2d hb_align, irgb fill = {})
        {
            auto& bitmap = slot->bitmap;
            if (bitmap.width == 0 || bitmap.rows == 0) return;
            auto layer_area = rect{};
            layer_area.size = { (si32)bitmap.width, (si32)bitmap.rows };
            layer_area.coor = { (si32)(pen.x + hb_align.x + slot->bitmap_left),
                                (si32)(pen.y + hb_align.y - slot->bitmap_top) };
            auto canvas_area = canvas.area();
            if (auto intersect = canvas_area.trim(layer_area))
            {
                auto dst_base = intersect.coor - canvas_area.coor;
                auto src_base = intersect.coor - layer_area.coor;
                auto src_data = bitmap.buffer;
                auto src_pitch = bitmap.pitch;
                auto draw_pixel = [&](si32 x, si32 y, byte alpha)
                {
                    auto dst_xy = twod{ dst_base.x + x, dst_base.y + y };
                    auto& dst_px = canvas[dst_xy];
                    if constexpr (std::is_same_v<std::decay_t<decltype(dst_px)>, irgb>)
                    {
                        if (fill.a == 0.f)
                        {
                            if (alpha == 255)
                            {
                                dst_px.r = 0.f; dst_px.g = 0.f; dst_px.b = 0.f;
                                dst_px.pack_alpha(255);
                            }
                            else
                            {
                                auto fgc_a = dst_px.has_extra_alpha() ? dst_px.get_extra_alpha() : byte{};
                                dst_px.pack_alpha(alpha + (255 - alpha) * fgc_a / 255);
                            }
                        }
                        else dst_px.blend_nonpma(fill, alpha);
                    }
                    else dst_px = (byte)std::min(255, dst_px + alpha);
                };
                if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) // 1-bit per pixel.
                {
                    for (auto row = 0; row < intersect.size.y; ++row)
                    {
                        auto src_row = src_data + (src_base.y + row) * src_pitch;
                        for (auto col = 0; col < intersect.size.x; ++col)
                        {
                            auto sx = src_base.x + col;
                            if (src_row[sx >> 3] & (0x80 >> (sx & 7)))
                            {
                                draw_pixel(col, row, 255);
                            }
                        }
                    }
                }
                else // 8-bit FT_PIXEL_MODE_GRAY.
                {
                    for (auto row = 0; row < intersect.size.y; ++row)
                    {
                        auto src_row = src_data + (src_base.y + row) * src_pitch + src_base.x;
                        for (auto col = 0; col < intersect.size.x; ++col)
                        {
                            if (auto alpha = src_row[col])
                            {
                                draw_pixel(col, row, alpha);
                            }
                        }
                    }
                }
            }
        }
        void draw_svg_to_canvas(auto& canvas, lunasvg::Bitmap const& svg_btm, rect layer_area)
        {
            if (!svg_btm.valid()) return;
            auto canvas_area = canvas.area();
            if (auto intersect = canvas_area.trim(layer_area))
            {
                auto dst_base = intersect.coor - canvas_area.coor;
                auto src_base = intersect.coor - layer_area.coor;
                auto* src_data = (ui32*)svg_btm.data();
                auto src_stride = svg_btm.stride() / sizeof(argb);
                for (auto y = 0; y < intersect.size.y; ++y)
                {
                    auto* src_row = src_data + (src_base.y + y) * src_stride + src_base.x;
                    for (auto x = 0; x < intersect.size.x; ++x)
                    {
                        auto src_px = argb{ src_row[x] }; // PMA sRGB.
                        if (src_px.chan.a > 0)
                        {
                            auto dst_xy = twod{ dst_base.x + x, dst_base.y + y };
                            auto& dst_px = canvas[dst_xy]; // PMA Linear.
                            if constexpr (std::is_same_v<std::decay_t<decltype(dst_px)>, irgb>)
                            {
                                auto pixel = irgb::pma_srgb_to_pma_linear(src_px); // PMA Linear.
                                if (dst_px.has_extra_alpha())
                                {
                                    auto fgc_a = dst_px.unpack_alpha();
                                    dst_px.blend_pma(pixel);
                                    dst_px.pack_alpha(fgc_a);
                                }
                                else
                                {
                                    dst_px.blend_pma(pixel);
                                }
                            }
                            else // Alpha-only canvas fallback
                            {
                                dst_px = (byte)std::min(255, dst_px + src_px.chan.a);
                            }
                        }
                    }
                }
            }
        }
        void draw_svg_to_canvas(auto& canvas,
                                lunasvg::Bitmap const& bitmap_black, // currentColor = #000000
                                lunasvg::Bitmap const& bitmap_trans, // currentColor = 0x00000000
                                lunasvg::Bitmap const& bitmap_white, // currentColor = #FFFFFF
                                rect layer_area)
        {
            if (!bitmap_black.valid() || !bitmap_trans.valid() || !bitmap_white.valid()) return;
            auto canvas_area = canvas.area();
            auto intersect = canvas_area.trim(layer_area);
            if (!intersect) return;
            auto dst_base = intersect.coor - canvas_area.coor;
            auto src_base = intersect.coor - layer_area.coor;
            auto src_stride_trans = bitmap_trans.stride() / sizeof(ui32);
            auto src_stride_black = bitmap_black.stride() / sizeof(ui32);
            auto src_stride_white = bitmap_white.stride() / sizeof(ui32);
            auto src_data_trans = (ui32 const*)bitmap_trans.data() + src_base.y * src_stride_trans;
            auto src_data_black = (ui32 const*)bitmap_black.data() + src_base.y * src_stride_black;
            auto src_data_white = (ui32 const*)bitmap_white.data() + src_base.y * src_stride_white;
            for (auto y = 0; y < intersect.size.y; ++y)
            {
                auto r_trans = src_data_trans + src_base.x;
                auto r_black = src_data_black + src_base.x;
                auto r_white = src_data_white + src_base.x;
                for (auto x = 0; x < intersect.size.x; ++x)
                {
                    auto white_px = argb{ r_white[x] };
                    if (white_px.chan.a > 0)
                    {
                        auto dst_xy = twod{ dst_base.x + x, dst_base.y + y };
                        auto& dst_px = canvas[dst_xy];
                        if constexpr (std::is_same_v<std::decay_t<decltype(dst_px)>, irgb>)
                        {
                            auto trans_px = argb{ r_trans[x] };
                            auto black_px = argb{ r_black[x] };
                            auto alpha = (byte)std::max(0, (si32)white_px.chan.r - black_px.chan.r);
                            auto fgc_a = dst_px.has_extra_alpha() ? dst_px.unpack_alpha() : byte{};
                            alpha = alpha + (255 - alpha) * fgc_a / 255;
                            dst_px.blend_pma(trans_px);
                            dst_px.pack_alpha(alpha);
                        }
                        else // Alpha-only canvas
                        {
                            dst_px = (byte)std::min(255, dst_px + white_px.chan.a);
                        }
                    }
                }
                src_data_trans += src_stride_trans;
                src_data_black += src_stride_black;
                src_data_white += src_stride_white;
            }
        }
        void resolveOTSVGVariables(std::span<char> data)
        {
            auto crop = view{ data.data(), data.size() };
            auto pos = crop.rfind("var("); // var(--name) or var(--name, defvalue) or var(--name, var(--name, defvalue)) ...
            while (pos != view::npos)
            {
                auto end = crop.find(')', pos);
                if (end != view::npos)
                {
                    auto comma = crop.find(',', pos);
                    if (comma != view::npos && comma < end)
                    {
                        data[pos] = data[pos + 1] = data[pos + 2] = data[pos + 3] = ' '; // Wipe "var(".
                        for (auto i = pos + 4; i <= comma; ++i) // "--name," -> "      ".
                        {
                            data[i] = ' ';
                        }
                        data[end] = ' '; // ')'->' '
                    }
                    else
                    {
                        for (auto i = pos; i <= end; ++i) // '(var(--name))'->' ... '.
                        {
                            data[i] = ' ';
                        }
                    }
                }
                if (pos == 0) break;
                pos = crop.rfind("var(", pos - 1);
            }
        }
        auto generate_DOM(std::span<char> svg_data)
        {
            resolveOTSVGVariables(svg_data);
            // currentColor test
            //auto test_view = view{ svg_data.data(), svg_data.size() };
            ////auto test_cc = utf::replace_all(test_view, "gold", "currentColor");
            //auto test_cc = utf::replace_all(test_view, "#C90900", "currentColor");
            //svg_data = test_cc;
            auto change_currentColor = [](std::span<char> data, view colorString) -> auto& // Workaround for currentColor.
            {
                assert(colorString.size() <= "currentColor"sv.size());
                static thread_local auto matches = std::vector<arch>{}; // List of currentColors positions within the document.
                matches.clear();
                auto pos = arch{};
                auto crop = view{ data.data(), data.size() };
                while((pos = crop.find("currentColor", pos)) != text::npos)
                {
                    matches.push_back(pos);
                    std::copy(colorString.begin(), colorString.end(), data.begin() + pos); // "#556677"
                    auto end = pos + "currentColor"sv.size();
                    pos += colorString.size();
                    std::fill(data.begin() + pos, data.begin() + end, ' '); // Trailing spaces.
                    pos = end;
                }
                return matches;
            };
            auto& matches = change_currentColor(svg_data, "#000000"); // Set black (default) for the currentColor if it is.
            auto document_black = lunasvg::Document::loadFromData(svg_data.data(), svg_data.size());
            //auto document_black = uptr<lunasvg::Document>{};
            auto document_trans = uptr<lunasvg::Document>{};
            auto document_white = uptr<lunasvg::Document>{};
            if (!document_black) // Fallback to \uFFFD "�".
            {
                static constexpr auto badsvg = R"==(<svg viewBox="0 0 1000 1000">
                                                        <path d="M 500,50 950,500 500,950 50,500 Z m -46.53619,594.80924 h 93.07238 v 93.07237 H 453.46381 Z M 430,381.07084 c 0,-50 30,-80 70,-80 40,0 70,30 70,80 0,50 -30,70 -55,95 -35,35 -45,65 -45,115 h 60 c 0,-30 10,-50 35,-75 25,-25 65,-60 65,-135 0,-80 -55,-140 -130,-140 -75,0 -130,60 -130,140 z" fill="currentColor" fill-rule="evenodd" />
                                                    </svg>)=="sv;
                //log("Broken svg data: ", utf::debase437(view{ svg_data.data(), svg_data.size() })); // Log corrupted document.
                auto black = utf::replace_all(badsvg, "currentColor", "#000000");
                document_black = lunasvg::Document::loadFromData(black.data(), black.size());
                auto trans = utf::replace_all(badsvg, "currentColor", "transparent");
                document_trans = lunasvg::Document::loadFromData(trans.data(), trans.size());
                auto white = utf::replace_all(badsvg, "currentColor", "#FFFFFF");
                document_white = lunasvg::Document::loadFromData(white.data(), white.size());
            }
            else if (document_black && matches.size()) // We have currentColors. Generate addidtional document layers.
            {
                                                // "currentColor"
                static constexpr auto pure_trans = "transparent "sv;
                static constexpr auto pure_white = "#FFFFFF     "sv;
                for (auto pos : matches)
                {
                    std::copy(pure_trans.begin(), pure_trans.end(), svg_data.begin() + pos);
                }
                document_trans = lunasvg::Document::loadFromData(svg_data.data(), svg_data.size());
                for (auto pos : matches)
                {
                    std::copy(pure_white.begin(), pure_white.end(), svg_data.begin() + pos);
                }
                document_white = lunasvg::Document::loadFromData(svg_data.data(), svg_data.size());
            }
            return std::to_array({ std::move(document_black),
                                   std::move(document_trans),
                                   std::move(document_white) });
        }
        void rasterize_glyph_DOM(auto& canvas, imagens::docs& svg_DOM, qiew sub_id, rect area)
        {
            static thread_local auto bitmaps = std::array<lunasvg::Bitmap, 3>();

            auto& [document_black_ptr, document_trans_ptr, document_white_ptr] = svg_DOM;
            if (!document_black_ptr) return;
            auto w = area.size.x;
            auto h = area.size.y;
            auto render_bitmap = [&](auto& document_ptr, auto& bitmap)
            {
                auto& document = *document_ptr;
                auto element = [&]
                {
                    if (sub_id.empty()) return document.documentElement();
                    auto e = document.getElementById(sub_id);
                    if (!e) // Render a whole document if sub_id not found.
                    {
                        e = document.documentElement();
                    }
                    return e;
                }();
                auto bounds = element.getBoundingBox().transform(element.getLocalMatrix());
                auto scale = std::min(w / bounds.w, h / bounds.h);
                auto tx = (w - bounds.w * scale) / 2.f - bounds.x * scale;
                auto ty = (h - bounds.h * scale) / 2.f - bounds.y * scale;
                auto matrix = lunasvg::Matrix{ scale, 0, 0, scale, tx, ty };
                if (bitmap.height() < h || bitmap.width() < w)
                {
                    bitmap = { w, h };
                }
                else
                {
                    bitmap.clear(0);
                }
                element.render(bitmap, matrix); // Premultiplied ARGB32 pixel data.
            };
            render_bitmap(document_black_ptr, bitmaps[0]);
            if (document_trans_ptr)
            {
                render_bitmap(document_trans_ptr, bitmaps[1]);
                render_bitmap(document_white_ptr, bitmaps[2]);
                draw_svg_to_canvas(canvas, bitmaps[0], bitmaps[1], bitmaps[2], area);
            }
            else
            {
                draw_svg_to_canvas(canvas, bitmaps[0], area);
            }
        }
        void rasterize_svg_DOM(auto& canvas, imagens::docs& svg_DOM, fp2d scale, fp2d offset_inside_document, qiew sub_id)
        {
            static thread_local auto bitmaps = std::array<lunasvg::Bitmap, 3>();

            auto& [document_black_ptr, document_trans_ptr, document_white_ptr] = svg_DOM;
            if (!document_black_ptr) return;
            auto area = canvas.area();
            auto w = area.size.x;
            auto h = area.size.y;
            auto render_bitmap = [&](auto& document_ptr, auto& bitmap)
            {
                if (bitmap.height() < h || bitmap.width() < w)
                {
                    bitmap = { w, h };
                }
                else
                {
                    bitmap.clear(0);
                }
                auto& document = *document_ptr;
                auto element = sub_id.empty() ? document.documentElement()
                                              : document.getElementById(sub_id);
                if (element) // Draw nothing if sub_id is not found.
                {
                    auto matrix = lunasvg::Matrix{ scale.x, 0, 0, scale.y, -offset_inside_document.x, -offset_inside_document.y };
                    if (sub_id && element != document.documentElement())
                    {
                        matrix *= element.getGlobalMatrix();
                    }
                    element.render(bitmap, matrix); // Premultiplied ARGB32 pixel data.
                }
            };
            render_bitmap(document_black_ptr, bitmaps[0]);
            if (document_trans_ptr)
            {
                render_bitmap(document_trans_ptr, bitmaps[1]);
                render_bitmap(document_white_ptr, bitmaps[2]);
                draw_svg_to_canvas(canvas, bitmaps[0], bitmaps[1], bitmaps[2], area);
            }
            else
            {
                draw_svg_to_canvas(canvas, bitmaps[0], area);
            }
        }
        void rasterize_single_run(sprite& glyph_mask, fp2d base_line, fonts::shaper& fs, bool monochromatic, bool antialiasing)
        {
            auto run_area = rect{};
            auto pen = base_line;
            auto is_colored = faux;
            auto colored_glyph_mode = FT_LOAD_NO_HINTING;
            auto monochromatic_mode = antialiasing ? FT_LOAD_FORCE_AUTOHINT : FT_LOAD_TARGET_MONO;
            for (auto& glyph : fs.glyphs) // Calc bounding box and check colors.
            {
                glyph.color = fonts::color_type::mono;
                if (!monochromatic)
                {
                    if (fs.colored == fonts::color_type::svg)
                    {
                        if (FT_Err_Ok == ::FT_Load_Glyph(fs.ft_face, glyph.index, FT_LOAD_COLOR))
                        {
                            if (fs.ft_face->glyph->format == FT_GLYPH_FORMAT_SVG)
                            {
                                glyph.color = fonts::color_type::svg;
                                is_colored = true;
                            }
                        }
                    }
                    else if (fs.colored == fonts::color_type::colr)
                    {
                        auto it = FT_LayerIterator{};
                        auto l_glyph = FT_UInt{};
                        auto l_color = FT_UInt{};
                        if (::FT_Get_Color_Glyph_Layer(fs.ft_face, glyph.index, &l_glyph, &l_color, &it))
                        {
                            glyph.color = fonts::color_type::colr;
                            is_colored = true; // Has a colored glyph within the run.
                        }
                    }
                }
                auto metrics_load_flags = glyph.color != fonts::color_type::mono ? colored_glyph_mode : monochromatic_mode; // Force AA in case of colored glyph.
                if (FT_Err_Ok == ::FT_Load_Glyph(fs.ft_face, glyph.index, metrics_load_flags))
                {
                    auto& metrics = fs.ft_face->glyph->metrics;
                    if (metrics.width && metrics.height)
                    {
                        auto horiBearingX = metrics.horiBearingX / 64.f;
                        auto horiBearingY = metrics.horiBearingY / 64.f;
                        auto glyph_area_coor = fp2d{ pen.x + glyph.align.x + horiBearingX, pen.y - (glyph.align.y + horiBearingY) };
                        auto glyph_area_size = fp2d{ metrics.width / 64.f, metrics.height / 64.f };
                        glyph.b_box.coor = std::floor(glyph_area_coor);
                        glyph.b_box.size = std::ceil(glyph_area_coor + glyph_area_size) - glyph.b_box.coor;
                        if (run_area)
                        {
                            run_area |= glyph.b_box;
                        }
                        else
                        {
                            run_area = glyph.b_box;
                        }
                    }
                    else
                    {
                        glyph.b_box = {};
                    }
                    pen.x += glyph.width;
                }
            }
            if (run_area)
            {
                pen = base_line;
                glyph_mask.set_area<irgb>(run_area, is_colored);
                auto render_fx = [&](auto canvas)
                {
                    for (auto& glyph : fs.glyphs) // Rasterize.
                    {
                        if (glyph.color == fonts::color_type::colr) // Colored glyph (COLR).
                        {
                            auto it = FT_LayerIterator{};
                            auto l_glyph = FT_UInt{};
                            auto l_color = FT_UInt{};
                            while (::FT_Get_Color_Glyph_Layer(fs.ft_face, glyph.index, &l_glyph, &l_color, &it))
                            {
                                if (FT_Err_Ok == ::FT_Load_Glyph(fs.ft_face, l_glyph, colored_glyph_mode | FT_LOAD_RENDER))
                                {
                                    auto* slot = fs.ft_face->glyph;
                                    auto fill = irgb{};
                                    if (l_color != 0xFFFF) // Use fgc if 0xFFFF or linear color from palette otherwise.
                                    {
                                        auto& cached_palette = fs.bare_face_ptr->palette;
                                        if (l_color < cached_palette.size())
                                        {
                                            fill = cached_palette[l_color];
                                        }
                                        else
                                        {
                                            fill.a = 1.f; // Fallback to black on errors.
                                        }
                                    }
                                    draw_layer_to_canvas(canvas, slot, pen, glyph.align, fill);
                                }
                            }
                        }
                        else if (glyph.color == fonts::color_type::svg) // Colored glyph (SVG).
                        {
                            if (FT_Err_Ok == ::FT_Load_Glyph(fs.ft_face, glyph.index, FT_LOAD_COLOR))
                            {
                                auto slot = fs.ft_face->glyph;
                                auto doc = (FT_SVG_Document)slot->other;
                                if (doc->svg_document_length)
                                {
                                    //log(text{ (char const*)doc->svg_document, doc->svg_document_length });
                                    //todo suggest that the lunasvg project do var(...) resolving on their side
                                    //todo suggest that the lunasvg project use custom allocators, this will solve memory allocation issues in one fell swoop

                                    // Looking for the cached lunasvg::Documents.
                                    auto svg_doc_id = (doc->start_glyph_id << 16) | doc->end_glyph_id;
                                    auto& svg_cache = fs.bare_face_ptr->svg_cache;
                                    auto svg_doc_iter = svg_cache.find(svg_doc_id);
                                    if (svg_doc_iter == svg_cache.end())
                                    {
                                        auto svg_data = std::span{ (char*)doc->svg_document, doc->svg_document_length };
                                        auto svg_DOM = generate_DOM(svg_data);
                                        svg_doc_iter = svg_cache.emplace(svg_doc_id, std::move(svg_DOM)).first;
                                    }
                                    static thread_local auto glyph_id = text{};
                                    glyph_id = "glyph" + std::to_string(glyph.index); // According to the OT-SVG standard, each glyph within a document must be contained within an element with id="glyph<index>".
                                    rasterize_glyph_DOM(canvas, svg_doc_iter->second, glyph_id, glyph.b_box);
                                }
                            }
                        }
                        else // Grayscale anti-aliasing or aliased B/W.
                        {
                            if (FT_Err_Ok == ::FT_Load_Glyph(fs.ft_face, glyph.index, monochromatic_mode | FT_LOAD_RENDER))
                            {
                                auto slot = fs.ft_face->glyph;
                                draw_layer_to_canvas(canvas, slot, pen, glyph.align);
                            }
                        }
                        pen.x += glyph.width;
                    }
                };
                is_colored ? render_fx(glyph_mask.raster<irgb>())
                           : render_fx(glyph_mask.raster<byte>());
            }
        }
        void rasterize(sprite& glyph_mask, cell const& c)
        {
            glyph_mask.type = sprite::alpha;
            if (c.xy() == 0) return;
            auto code_iter = utf::cpit{ c.txt() };
            codepoints.clear();
            auto flip_swap = 0;
            auto monochromatic = faux;
            auto img_alignment = bind{ snap::none, snap::none };
            while (code_iter)
            {
                auto codepoint = code_iter.next();
                if (codepoint.cdpoint >= utf::vs04_code && codepoint.cdpoint <= utf::vs16_code)
                {
                         if (codepoint.cdpoint == utf::vs15_code) monochromatic = true;
                    else if (codepoint.cdpoint == utf::vs16_code) monochromatic = faux;
                    else if (codepoint.cdpoint == utf::vs10_code) imagens::rotate_fx(flip_swap, imagens::ccw::r90 ); // Rotate 90° CCW
                    else if (codepoint.cdpoint == utf::vs11_code) imagens::rotate_fx(flip_swap, imagens::ccw::r180); // Rotate 180° (=FlipX+FlipY)
                    else if (codepoint.cdpoint == utf::vs12_code) imagens::rotate_fx(flip_swap, imagens::ccw::r270); // Rotate 270° CCW
                    else if (codepoint.cdpoint == utf::vs13_code) imagens::mirror_fx(flip_swap, imagens::flips::hz); // Horizontal flip (FlipX)
                    else if (codepoint.cdpoint == utf::vs14_code) imagens::mirror_fx(flip_swap, imagens::flips::vt); // Vertical flip (FlipY)
                    else if (codepoint.cdpoint == utf::vs04_code) img_alignment.x = snap::head;
                    else if (codepoint.cdpoint == utf::vs05_code) img_alignment.x = snap::center;
                    else if (codepoint.cdpoint == utf::vs06_code) img_alignment.x = snap::tail;
                    else if (codepoint.cdpoint == utf::vs07_code) img_alignment.y = snap::head;
                    else if (codepoint.cdpoint == utf::vs08_code) img_alignment.y = snap::center;
                    else if (codepoint.cdpoint == utf::vs09_code) img_alignment.y = snap::tail;
                }
                else if (utf::non_control(codepoint.cdpoint))
                {
                    codepoints.push_back(codepoint.cdpoint);
                }
            }
            if (codepoints.empty()) return;

            auto format = font_style::regular;
            if (c.itc()) format |= font_style::italic;
            if (c.bld()) format |= font_style::bold;

            auto& f2 = fcache.find_family(codepoints);
            auto& f = f2.select_font_face(codepoints, format);
            if (!f.fthb_pair_cache[0].fthb_pair) return;
            monochromatic |= !f.bare_face_ptr->is_color;

            auto base_char = codepoints.front();
            auto is_box_drawing = base_char >= 0x2320  && (base_char <= 0x23D0   // ⌠ ⌡ ... ⎛ ⎜ ⎝ ⎞ ⎟ ⎠ ⎡ ⎢ ⎣ ⎤ ⎥ ⎦ ⎧ ⎨ ⎩ ⎪ ⎫ ⎬ ⎭ ⎮ ⎯ ⎰ ⎱ ⎲ ⎳ ⎴ ⎵ ⎶ ⎷ ⎸ ⎹ ... ⏐
                              || (base_char >= 0x2500  && (base_char <  0x259F   // Box Elements
                              //|| (base_char >= 0x25A0  && (base_char <= 0x25FF   // Geometric Shapes
                              || (base_char >= 0xE0B0  && (base_char <= 0xE0B3   // Powerline Arrows
                              || (base_char >= 0x1CC00 && (base_char <= 0x1CEBF  // Legacy Computing Supplement. inc Large Type Pieces: U+1CE1A-1CE50
                              || (base_char >= 0x1F67C && (base_char <= 0x1F67F  // Ornamental Dingbats: U+1F67C-1F67F 🙼 🙽 🙾 🙿
                              || (base_char >= 0x1FB00 && (base_char <= 0x1FBFF))))))))))); // Symbols for Legacy Computing
            auto transform = is_box_drawing ? f.transform : f.transform_letters;
            auto em_height = is_box_drawing ? f.em_height : f.em_height_letters;
            auto base_line = f.base_line;
            auto actual_height = (fp32)cellsz.y;
            auto grid_step = (fp32)cellsz.x;
            auto mtx = c.mtx();
            auto matrix = fp2d{ mtx * cellsz };
            flip_swap = imagens::xlate[flip_swap & 7]; // Convert between the "pull-based" and the "push-based" renderer (we accumulate tranformations in "pull_based").
            auto swapxy = flip_swap & 1;
            if (swapxy)
            {
                std::swap(matrix.x, matrix.y);
                std::swap(mtx.x, mtx.y);
                auto ratio = grid_step / actual_height;
                transform     *= ratio;
                em_height     *= ratio;
                base_line     *= ratio;
                actual_height *= ratio;
                grid_step     *= ratio;
            }

            //todo revise
            auto hb_ufuncs = ::hb_unicode_funcs_get_default();
            auto hb_script = ::hb_unicode_script(hb_ufuncs, base_char); // Map from 0-999 numbers to 4-letter ISO tags (like 215 -> "Latn").
            auto is_rtl = ::hb_script_get_horizontal_direction(hb_script) == HB_DIRECTION_RTL;
            auto cache_index = mtx.y == 1 && !swapxy ? (si32)is_box_drawing
                                                     : (si32)is_box_drawing + 2;
            auto [hb_font, ft_face] = f.select_face_by_em_height(em_height, cache_index);
            fcache.font_shaper.hb_font = hb_font;
            fcache.font_shaper.ft_face = ft_face;
            fcache.font_shaper.colored = f2.color;
            fcache.font_shaper.bare_face_ptr = f.bare_face_ptr;
            auto length = fcache.font_shaper.generate_glyph_run(codepoints, hb_script, is_rtl, transform, f2.monospaced, grid_step); // Generate glyph run and get its length in pixels (fp32).
            auto actual_width = swapxy ? std::max(1.f, length) :
                        is_box_drawing ? std::max(1.f, std::floor((length / cellsz.x))) * cellsz.x
                                       : std::max(1.f, std::ceil(((length - (mtx.y/*glyph scale*/ * 0.114f/*min=0.113: Bold+Italic Courier V*/) * cellsz.x) / cellsz.x))) * cellsz.x;
            auto k = 1.f;
            if (actual_width > matrix.x) // Check if the glyph exceeds the matrix width. (scale down)
            {
                k = matrix.x / length;
                length       = matrix.x;
                actual_width = matrix.x;
                actual_height *= k;
                em_height     *= k;
                for (auto& glyph : fcache.font_shaper.glyphs)
                {
                    glyph.width *= k;
                    glyph.align *= k;
                }
            }
            else if (actual_height < matrix.y || actual_width < matrix.x) // Check if the glyph is too small for the matrix. (scale up)
            {
                k = std::min(matrix.x / actual_width, matrix.y / actual_height);
                length        *= k;
                actual_width  *= k;
                actual_height *= k;
                base_line     *= k;
                em_height     *= k;
                for (auto& glyph : fcache.font_shaper.glyphs)
                {
                    glyph.width *= k;
                    glyph.align *= k;
                }
                k = 1.f;
            }
            if (!f2.monospaced && !is_box_drawing)
            {
                auto offset = matrix.x - length; // This (using length) will allow us to seamlessly connect the two fragments.
                if (img_alignment.x == snap::none || img_alignment.x == snap::center)
                {
                    if (is_rtl) base_line.x -= offset / 2.f; // Centrify actual proportional glyph as is.
                    else        base_line.x += offset / 2.f; //
                }
                else if (img_alignment.x == snap::tail)
                {
                    if (is_rtl) base_line.x -= offset;
                    else        base_line.x += offset;
                }
            }
            else if (img_alignment.x != snap::none && actual_width < matrix.x)
            {
                auto offset = matrix.x - actual_width;
                if (img_alignment.x == snap::center)
                {
                    if (is_rtl) base_line.x -= offset / 2.f; // Center the cell containing the glyph, not the glyph outline itself.
                    else        base_line.x += offset / 2.f; //
                }
                else if (img_alignment.x == snap::tail)
                {
                    if (is_rtl) base_line.x -= offset;
                    else        base_line.x += offset;
                }
                //else if (img_alignment.x == snap::head) base_line.x = 0;
            }
            if (img_alignment.y != snap::none && actual_height < matrix.y)
            {
                base_line.y *= k;
                     if (img_alignment.y == snap::center) base_line.y += (matrix.y - actual_height) / 2.f;
                else if (img_alignment.y == snap::tail  ) base_line.y += matrix.y - actual_height;
                //else if (img_alignment.y == snap::head  ) base_line.y *= k;
            }

            //todo optimize
            auto [hb_font2, ft_face2] = f.select_face_by_em_height(em_height, cache_index);
            fcache.font_shaper.hb_font = hb_font2;
            fcache.font_shaper.ft_face = ft_face2;
            rasterize_single_run(glyph_mask, base_line, fcache.font_shaper, monochromatic, aamode);

            //auto src_bitmap = glyph_mask.raster<byte>();
            //auto bline = rect{base_line, { cellsz.x, 1 } };
            //netxs::onrect(src_bitmap, bline, [](auto& c){ c = std::min(255, c + 64); });
            if (glyph_mask.area && flip_swap)
            {
                glyph_mask.transform<irgb>(flip_swap, matrix);
            }
        }
        void rasterize_svg_document(imagens::image::bitmap_t& bitmap, imagens::docs& dom, qiew sub_id, imagens::image::gb_attrs_t& gb_attrs)
        {
            auto& image_dom = *dom[0];
            auto orig_full_sz_fp = fp2d{ image_dom.width(), image_dom.height() }; // Original doc size (float).
            auto u   = gb_attrs[imagens::gb::u  ];
            auto v   = gb_attrs[imagens::gb::v  ];
            auto uw  = gb_attrs[imagens::gb::uw ];
            auto vh  = gb_attrs[imagens::gb::vh ];
            auto x   = gb_attrs[imagens::gb::x  ];
            auto y   = gb_attrs[imagens::gb::y  ];
            auto w   = gb_attrs[imagens::gb::w  ];
            auto h   = gb_attrs[imagens::gb::h  ];
            auto tr  = gb_attrs[imagens::gb::tr ];
            auto fit = gb_attrs[imagens::gb::fit];
            if (!std::isnormal(orig_full_sz_fp.x) || !std::isnormal(orig_full_sz_fp.y))
            {
                bitmap.fragment.set_area<irgb>(rect{});
                return;
            }
            if (!std::isnormal(uw)) uw = 1.f;
            if (!std::isnormal(vh)) vh = 1.f;
            auto wh   = fp2d{ w, h };
            auto uv   = fp2d{ u, v };
            auto uvwh = fp2d{ uw, vh };
            auto final_frag_sz = orig_full_sz_fp * uvwh; // Rendered fragment size (float).
            wh *= cellsz;
            auto bounding_rect_pixels = std::round(wh); // Document bounding box size in pixels.
            bitmap.xy = twod{ std::round(fp2d{ x, y } * cellsz) };

            if ((si32)tr & 1)
            {
                std::swap(bounding_rect_pixels.x, bounding_rect_pixels.y);
            }
            auto ratio = bounding_rect_pixels / final_frag_sz;
            auto scale = fp2d{ dot_11 };
            switch ((si32)fit)
            {
                case scale_mode::none:    /*final_frag_sz = final_frag_sz;*/ break;
                case scale_mode::inside:  { auto _k = std::min(ratio.x, ratio.y); scale = { _k, _k }; final_frag_sz *= _k; } break;
                case scale_mode::outside: { auto _k = std::max(ratio.x, ratio.y); scale = { _k, _k }; final_frag_sz *= _k; } break;
                case scale_mode::stretch: scale = bounding_rect_pixels / final_frag_sz; final_frag_sz = bounding_rect_pixels; break;
            }
            // Apply system limits.
            auto px_limits = std::max(dot_11, skin::globals().max_value * cellsz);
            final_frag_sz = std::clamp(final_frag_sz, fp2d{ dot_11 }, fp2d{ px_limits });

            static thread_local auto full_doc_tmp_buffer = netxs::sprite{ *std::pmr::new_delete_resource() };
            bitmap.scaled_fragment_area = rect{ dot_00, std::ceil(final_frag_sz) };
            full_doc_tmp_buffer.set_area<irgb>(bitmap.scaled_fragment_area);
            auto tmp_document_block = full_doc_tmp_buffer.raster<irgb>();
            tmp_document_block.zeroize();
            auto offset_inside_document = uv * orig_full_sz_fp * scale;
            rasterize_svg_DOM(tmp_document_block, dom, scale, offset_inside_document, sub_id);

            // Trim all transparent pixels.
            auto nested_fragment_area = full_doc_tmp_buffer.get_minimal_non_transparent_area_for_pma<irgb>();
            bitmap.fragment.set_area<irgb>(nested_fragment_area);
            if (nested_fragment_area)
            {
                auto dst_fragment_block = bitmap.fragment.raster<irgb>();
                netxs::onbody(tmp_document_block, dst_fragment_block, [](auto& src, auto& dst){ dst = src; });
            }
        }
        void draw_glyph(auto& canvas, sprite& glyph_mask, twod offset, argb fgc, bool semi_transparent = faux)
        {
            auto box = glyph_mask.area.shift(offset);
            auto f_fgc = irgb::nonpma_srgb_to_pma_linear(fgc);
            if (glyph_mask.type == sprite::color)
            {
                auto global_alpha = semi_transparent ? 0.5f : 1.0f; // Triggers on SGR 7 (reverse video). Makes emoji semi-transparent on selection.
                auto fx = [f_fgc, global_alpha](argb& dst, irgb src) //todo unify: same code in draw_image()
                {
                    if (src.a == 0.f) return;
                    auto f_dst = irgb::pma_srgb_to_pma_linear(dst);
                    if (src.has_extra_alpha())
                    {
                        auto fgc_alpha = src.unpack_alpha();
                        if (fgc_alpha > 0)
                        {
                            f_dst.blend_pma(f_fgc, fgc_alpha);
                        }
                    }
                    dst = irgb::pma_linear_to_pma_srgb(f_dst.blend_pma(src * global_alpha));
                };
                auto raster = netxs::raster{ std::span{ (irgb*)glyph_mask.bits.data(), (size_t)glyph_mask.area.length() }, box };
                netxs::onclip(canvas, raster, fx);
            }
            else
            {
                auto fx = [fgc, f_fgc](argb& dst, byte src)
                {
                    if (src == 0) return;
                    if (src == 255)
                    {
                        dst = fgc;
                    }
                    else
                    {
                        auto f_dst = irgb::pma_srgb_to_pma_linear(dst);
                        dst = irgb::pma_linear_to_pma_srgb(f_dst.blend_pma(f_fgc, src));
                    }
                };
                auto raster = netxs::raster{ std::span{ (byte*)glyph_mask.bits.data(), (size_t)glyph_mask.area.length() }, box };
                netxs::onclip(canvas, raster, fx);
            }
        }
        void draw_image(auto& canvas, imagens::image::bitmap_t& bitmap, twod offset, argb fgc, bool semi_transparent, si32 xform)
        {
            auto& image_mask = bitmap.fragment;
            auto f_fgc = irgb::nonpma_srgb_to_pma_linear(fgc);
            auto global_alpha = semi_transparent ? 0.5f : 1.0f; // Triggers on SGR 7 (reverse video).
            assert(image_mask.type == sprite::color);
            auto raster = netxs::raster{ std::span{ (irgb*)image_mask.bits.data(), (size_t)image_mask.area.length() }, image_mask.area };
            auto fx = [f_fgc, global_alpha](argb& dst, irgb src) //todo unify: same code in draw_glyph()
            {
                if (src.a == 0.f) return;
                auto f_dst = irgb::pma_srgb_to_pma_linear(dst);
                if (src.has_extra_alpha())
                {
                    auto fgc_alpha = src.unpack_alpha();
                    if (fgc_alpha > 0)
                    {
                        f_dst.blend_pma(f_fgc, fgc_alpha);
                    }
                }
                dst = irgb::pma_linear_to_pma_srgb(f_dst.blend_pma(src * global_alpha));
            };
            // xform on write
            auto canvas_clip = canvas.clip(); // Cell placeholder.
            auto document_area = bitmap.scaled_fragment_area.shift(offset); // Raster inside the document fragment.
            netxs::xform_render(canvas, canvas_clip, raster, document_area, xform, fx);
        }
        // Image Test.
        //rect ph;
        auto render_layer(auto& canvas, rect placeholder, argb fgc, imagens::image& image, qiew sub_id, imagens::image::bitmap_t& bitmap, imagens::image::gb_attrs_t& gb_attrs, twod image_WH, bool inv)
        {
            if (bitmap.fragment.type == sprite::undef && image.document.size())
            {
                if (!image.dom[0])
                {
                    image.dom = generate_DOM(image.document);
                }
                if (image.dom[0])
                {
                    rasterize_svg_document(bitmap, image.dom, sub_id, gb_attrs);
                }
            }
            if (bitmap.fragment.area)
            {
                auto image_align = (si32)gb_attrs[imagens::gb::a ];
                auto image_xform = (si32)gb_attrs[imagens::gb::tr];

                // Alignment.
                auto get_off = [](auto align, auto diff)
                {
                    return (align == (si32)bias::right)            ? diff
                         : (align == (si32)bias::center || !align) ? diff / 2
                                                                   : 0;
                };
                auto align = twod{ get_off(image_align & 0b0011, image_WH.x - bitmap.scaled_fragment_area.size.x),
                                   get_off(image_align >> 2,     image_WH.y - bitmap.scaled_fragment_area.size.y) };
                auto fragment_area_coor = bitmap.scaled_fragment_area.coor + align;
                if (image_xform & 1) // ok.
                {
                    std::swap(fragment_area_coor.x, fragment_area_coor.y);
                }
                // Rendering.
                auto offset = placeholder.coor + bitmap.xy + fragment_area_coor;
                draw_image(canvas, bitmap, offset, fgc, inv, image_xform);
            }
            // Image Test.
            //if (bitmap.fragment.area)
            //{
            //    netxs::onrect(canvas, rect{ ph.coor + dot_22 + ph.size / dot_33, ph.size / dot_33 }, [](auto& p){ p = argb{ tint::purecyan }; });
            //}
            //else
            //{
            //    auto clr = image.dom[0] && image.document.size() && bitmap.fragment.type == sprite::undef ? tint::puremagenta
            //             : !image.document.size() ? tint::pureyellow
            //             : bitmap.fragment.type != sprite::undef ? tint::purered
            //             : !image.dom[0] ? tint::purewhite
            //             : tint::bluedk;
            //    netxs::onrect(canvas, rect{ ph.coor + dot_22 + ph.size / dot_33, ph.size / dot_33 }, [&](auto& p){ p = argb{ clr }; });
            //}
        }
        void render_layers(gui::bits& canvas, rect placeholder, argb fgc, imagens::image& image, qiew sub_id, imagens::image::bitmap_t& bitmap, imagens::image::gb_attrs_t& gb_attrs, twod image_WH, twod wh, bool inv)
        {
            std::erase_if(image.layers, [&](auto& l) // Iterate over layers.
            {
                if (!l.touched)
                {
                    l.touched = true;
                    if (auto layer_ptr = l.image_wptr.lock())
                    {
                        auto& layer = *layer_ptr;
                        l.sync_attrs_with_base(layer, image_WH, wh);
                        render_layers(canvas, placeholder, fgc, layer, l.sub_id, l.bitmap, l.gb_attrs, image_WH, wh, inv);
                    }
                    else // Drop if the layer is expired.
                    {
                        return true;
                    }
                    l.touched = faux;
                }
                return faux;
            });
            render_layer(canvas, placeholder, fgc, image, sub_id, bitmap, gb_attrs, image_WH, inv);
        }
        auto render_image(auto& canvas, rect placeholder, argb fgc, cell const& c)
        {
            if (auto image_cr = c.get_image_cr(); image_cr.x != 0 && image_cr.y != 0)
            {
                // Image Test.
                //ph = placeholder;
                auto image_index = c.get_image_index();
                auto wh = c.get_image_WH();
                auto images = cell::images(); // Lock.
                if (auto image_ptr = images.exists(image_index)) // We form all image requests on dtvt recv stage.
                {
                    auto image_WH = wh * cellsz;
                    auto inv = c.inv();
                    placeholder.coor -= (image_cr - dot_11) * cellsz;
                    auto& image = *image_ptr;
                    render_layers(canvas, placeholder, fgc, image, image.sub_id, image.bitmap, image.gb_attrs, image_WH, wh, inv);
                }
                // Image Test.
                //else
                //{
                //    netxs::onrect(canvas, rect{ ph.coor + dot_22, ph.size / dot_33 }, [](auto& p){ p = argb{ tint::puremagenta }; });
                //}
            }
        }
        void draw_shadows(auto& canvas, rect placeholder, cell const& c)
        {
            if (auto shadow = c.dim()) // Render shadow if it is.
            {
                auto& shadow_raster = cgi_shadow[shadow];
                auto offset = placeholder.coor;
                draw_glyph(canvas, shadow_raster, offset, argb{ tint::pureblack });
            }
        }
        template<class T = noop>
        void draw_cell(auto& canvas, rect placeholder, cell const& c, T&& blink_canvas = {})
        {
            static constexpr auto blink_canvas_specified = !std::is_same_v<std::decay_t<T>, noop>;
            placeholder.trimby(canvas.area());
            if (!placeholder) return;
            auto [image_index, image_ontop] = c.get_image_ontop();
            auto blinking = blink_canvas_specified && c.blk() && !c.hid();
            auto fgc = c.fgc();
            auto bgc = c.bgc();
            if (c.inv()) std::swap(fgc, bgc);

            // Build background.
            canvas.clip(placeholder);
            auto target_ptr = &canvas;
            netxs::onrect(canvas, placeholder, cell::shaders::full(bgc));
            if (image_index && !image_ontop)
            {
                render_image(canvas, placeholder, fgc, c);
            }
            if constexpr (blink_canvas_specified)
            if (blinking) // Copy background to the the blinking layer to fix DWM that doesn't take gamma into account during layered window blending.
            {
                target_ptr = &blink_canvas;
                blink_canvas.clip(placeholder);
                netxs::onclip(canvas, blink_canvas, [&](auto& dst, auto& src){ src = dst; });
            }

            auto& target = *target_ptr;
            while (!c.hid()) // Render visible glyph.
            {
                if (auto u = c.und())
                {
                    auto index = c.unc();
                    auto color = index ? argb{ argb::vt256[index] }.alpha(fgc.alpha()) : fgc;
                    if (u == unln::line)
                    {
                        auto block = fcache.underline;
                        block.coor += placeholder.coor;
                        netxs::onrect(target, block, cell::shaders::full(color));
                    }
                    else if (u == unln::dotted)
                    {
                        auto block = fcache.underline;
                        block.coor += placeholder.coor;
                        auto limit = block.coor.x + block.size.x;
                        block.size.x = std::max(2, block.size.y);
                        auto stepx = 3 * block.size.x;
                        block.coor.x -= netxs::grid_mod(placeholder.coor.x, stepx);
                        while (block.coor.x < limit)
                        {
                            netxs::onrect(target, block.trim(placeholder), cell::shaders::full(color));
                            block.coor.x += stepx;
                        }
                    }
                    else if (u == unln::dashed)
                    {
                        auto block = fcache.dashline;
                        block.coor += placeholder.coor;
                        netxs::onrect(target, block, cell::shaders::full(color));
                    }
                    else if (u == unln::biline)
                    {
                        auto b1 = fcache.doubline1;
                        auto b2 = fcache.doubline2;
                        auto offset = placeholder.coor;
                        b1.coor += offset;
                        b2.coor += offset;
                        netxs::onrect(target, b1, cell::shaders::full(color));
                        netxs::onrect(target, b2, cell::shaders::full(color));
                    }
                    else if (u == unln::wavy)
                    {
                        auto& wavy_raster = cgi_glyphs[synthetic::wavyunderline];
                        auto offset = placeholder.coor;
                        auto fract4 = wavy_raster.area.size.x - cellsz.x; // synthetic::wavyunderline has a bump at the beginning to synchronize the texture offset.
                        offset.x -= netxs::grid_mod(offset.x, fract4);
                        draw_glyph(target, wavy_raster, offset, color);
                    }
                    else
                    {
                        auto block = fcache.underline;
                        block.coor += placeholder.coor;
                        netxs::onrect(target, block, cell::shaders::full(color));
                    }
                }
                if (c.stk())
                {
                    auto block = fcache.strikeout;
                    block.coor += placeholder.coor;
                    netxs::onrect(target, block, cell::shaders::full(fgc));
                }
                if (c.ovr())
                {
                    auto block = fcache.overline;
                    block.coor += placeholder.coor;
                    netxs::onrect(target, block, cell::shaders::full(fgc));
                }
                if (c.xy() == 0)
                {
                    break;
                }
                auto token = c.tkn();
                if (c.itc()) token ^= 0xAAAA'AAAA'AAAA'AA00; // Randomize token to differentiate italics (0xb101010...0000'0000 excluding matrix metadata).
                if (c.bld()) token ^= 0x5555'5555'5555'5500; // Randomize token to differentiate bolds (0xb010101...0000'0000 excluding matrix metadata).
                auto iter = glyphs.find(token);
                if (iter == glyphs.end())
                {
                    if (c.jgc())
                    {
                        iter = glyphs.emplace(token, mono_buffer).first;
                    }
                    else break;
                }
                auto& glyph_mask = iter->second;
                if (glyph_mask.type == sprite::undef)
                {
                    if (c.jgc())
                    {
                        rasterize(glyph_mask, c);
                    }
                    else break;
                }
                if (glyph_mask.area)
                {
                    auto [w, h, x, y] = c.whxy();
                    if (x != 0 && y != 0)
                    {
                        auto offset = placeholder.coor - twod{ cellsz.x * (x - 1), cellsz.y * (y - 1) };
                        //todo implement a contour or a shadow layer
                        //if (bgc.alpha() < 2 && fgc == argb{ purewhite })
                        //{
                        //    auto blk = argb{ pureblack };
                        //    draw_glyph(target, glyph_mask, offset - dot_10, blk);
                        //    draw_glyph(target, glyph_mask, offset + dot_10, blk);
                        //    draw_glyph(target, glyph_mask, offset - dot_01, blk);
                        //    draw_glyph(target, glyph_mask, offset + dot_01, blk);
                        //    draw_glyph(target, glyph_mask, offset - dot_11, blk);
                        //    draw_glyph(target, glyph_mask, offset + dot_11, blk);
                        //    draw_glyph(target, glyph_mask, offset - dot_01 + dot_10, blk);
                        //    draw_glyph(target, glyph_mask, offset + dot_01 - dot_10, blk);
                        //}
                        draw_glyph(target, glyph_mask, offset, fgc, c.inv());
                    }
                }
                //if (bgc.alpha()< 2 && fgc == argb{ purewhite })
                //{
                //    // hilight glyph edges
                //}
                break;
            }

            if (image_index && image_ontop)
            {
                if (blinking)
                {
                    if constexpr (blink_canvas_specified)
                    {
                        render_image(canvas, placeholder, bgc, c);
                        draw_shadows(canvas, placeholder, c);

                        render_image(target, placeholder, fgc, c);
                        draw_shadows(target, placeholder, c);
                    }
                }
                else
                {
                    render_image(canvas, placeholder, fgc, c);
                    draw_shadows(canvas, placeholder, c);
                }
            }
            else
            {
                draw_shadows(canvas, placeholder, c);
                if constexpr (blink_canvas_specified)
                if (blinking)
                {
                    draw_shadows(target, placeholder, c);
                }
            }
        }
    };

    struct winbase : base
    {
        using grip = netxs::misc::szgrips;
        using s11n = netxs::directvt::binary::s11n;
        using title = ui::pro::title;
        using focus = ui::pro::focus;
        using kmap = input::key::kmap;

        static constexpr auto classname = basename::gui_window;
        static constexpr auto shadow_dent = dent{ dot_11 } * 3;
        static constexpr auto wheel_delta_base = 120; // WHEEL_DELTA

        struct blink
        {
            span init{}; // blink: Specified blinking interval.
            span rate{}; // blink: Current blinking interval.
            bool show{}; // blink: Blinking layer is active.
            byts mask{}; // blink: Blinking cells map.
            si32 poll{}; // blink: Blinking cells count.
        };
        struct bttn
        {
            static constexpr auto left     = 1 << 0;
            static constexpr auto right    = 1 << 1;
            static constexpr auto middle   = 1 << 2;
            static constexpr auto xbutton1 = 1 << 3;
            static constexpr auto xbutton2 = 1 << 4;
        };
        struct by
        {
            static constexpr auto mouse = 1 << 0;
            static constexpr auto keybd = 1 << 1;
        };
        struct timers
        {
            static constexpr auto _counter   = __COUNTER__ + 1;
            static constexpr auto none       = __COUNTER__ - _counter;
            static constexpr auto blink      = __COUNTER__ - _counter;
            static constexpr auto clipboard  = __COUNTER__ - _counter;
            static constexpr auto shiftkeys  = __COUNTER__ - _counter;
        };
        struct ipc
        {
            #define ipc_t \
            X(drop_focus) /* Order to drop any focus.              */ \
            /*X(take_focus)  Order to take OS focus.               */ \
            X(main_focus) /* Advertise OS focus owner.             */ \
            X(solo_focus) /* Set solo focus.                       */ \
            X(pass_focus) /* Handoff os focus to the neighbors.    */ \
            X(join_focus) /* Join the window to the focus group.   */ \
            X(free_focus) /* Drop the window from the focus group. */ \
            X(wmsg_focus) /* System focus event (win32).           */ \
            X(pass_input) /* Pass keybd input.                     */ \
            X(expose_win) /* Order to expose window.               */ \
            X(make_ontop) /* Order to make window topmost.         */ \
            X(set_normal) /* Order to make window notopmost.       */ \
            X(no_command) /* Noop. Just to update.                 */ \
            X(cmd_w_data) /* Command with payload.                 */ \
            X(send_reply) /* Command reply.                        */
            static constexpr auto _base = 99900;
            static constexpr auto _counter = __COUNTER__ + 1;
            #define X(cmd) static constexpr auto cmd = _base + __COUNTER__ - _counter;
            ipc_t
            #undef X
            static constexpr auto _str = std::to_array({
                #define X(cmd) #cmd,
                ipc_t
                #undef X
            });
            #undef ipc_t
            static auto str(auto cmd) { return _str[cmd - _base]; }
        };
        struct task
        {
            static constexpr auto _counter = 1 + __COUNTER__;
            static constexpr auto blink    = 1 << (__COUNTER__ - _counter);
            static constexpr auto moved    = 1 << (__COUNTER__ - _counter);
            static constexpr auto sized    = 1 << (__COUNTER__ - _counter);
            static constexpr auto grips    = 1 << (__COUNTER__ - _counter);
            static constexpr auto hover    = 1 << (__COUNTER__ - _counter);
            static constexpr auto inner    = 1 << (__COUNTER__ - _counter);
            static constexpr auto header   = 1 << (__COUNTER__ - _counter);
            static constexpr auto footer   = 1 << (__COUNTER__ - _counter);
            static constexpr auto tooltip  = 1 << (__COUNTER__ - _counter);
            static constexpr auto all = -1;
        };
        struct cont
        {
            si32  cmd;
            byts  buf;
            void* ptr;
            ui32  len;
        };
        struct foci
        {
            using uset = std::unordered_set<ui32>;
            using sync = std::mutex;

            sync mutex{}; // foci: Mutex.
            uset group{}; // foci: Members including leader.
            bool has_gear_focus{}; // foci: Window has gear focus (to prevent focus on hover an inactive member window).
            bool os_focused{}; // foci: Master (wm) window has OS input focus.
            ui32 owner{}; // foci: Our master window id.

            void insert(ui32 target)
            {
                auto lock = std::lock_guard{ mutex };
                group.insert(target);
            }
            bool any_focused()
            {
                auto lock = std::lock_guard{ mutex };
                if (os_focused)
                {
                    group.insert(owner);
                }
                return !group.empty();
            }
            bool is_os_focused()
            {
                auto lock = std::lock_guard{ mutex };
                return os_focused;
            }
            bool _refocus_inside_group(ui32 new_focused_id)
            {
                auto switch_inside_the_group = new_focused_id && std::ranges::find_if(group, [&](auto t){ return t == new_focused_id; }) != group.end();
                return switch_inside_the_group;
            }
            bool try_set_os_focused(bool new_state, ui32 new_focused_id)
            {
                auto lock = std::lock_guard{ mutex };
                auto refocused = (new_state && group.size()) || _refocus_inside_group(new_focused_id);
                if (refocused)
                {
                    os_focused = new_state;
                }
                return !refocused;
            }
            bool focused()
            {
                auto lock = std::lock_guard{ mutex };
                return !group.empty();
            }
            bool get_gear_focus()
            {
                auto lock = std::lock_guard{ mutex };
                return has_gear_focus;
            }
            void _set_gear_focus(bool new_state)
            {
                has_gear_focus = new_state;
                if constexpr (debug_foci) log(ansi::clr(magentalt, "has_gear_focus=", new_state));
            }
            void set_gear_focus(bool new_state)
            {
                auto lock = std::lock_guard{ mutex };
                _set_gear_focus(new_state);
            }
            void erase_target(ui32 target)
            {
                auto lock = std::lock_guard{ mutex };
                group.erase(target);
            }
            auto erase_and_focused()
            {
                auto lock = std::lock_guard{ mutex };
                group.clear();
                return os_focused;
            }
            auto full_erase_and_copy(ui32 target)
            {
                auto lock = std::lock_guard{ mutex };
                group.erase(target);
                auto local_group_copy = std::vector<ui32>{};
                _copy_peers(local_group_copy);
                group.clear();
                return std::pair{ local_group_copy, os_focused };
            }
            bool clear_and_is_os_focused()
            {
                auto lock = std::lock_guard{ mutex };
                auto bus_was_on = !group.empty();
                group.clear();
                if (bus_was_on)
                {
                    _set_gear_focus(faux);
                }
                return os_focused;
            }
            void _copy_peers(std::vector<ui32>& group_copy)
            {
                group_copy.clear();
                group_copy.reserve(group.size());
                std::for_each(group.begin(), group.end(), [&](auto t){ if (t != owner) group_copy.push_back(t); });
            }
            auto copy_group(ui32 joining_target)
            {
                auto lock = std::lock_guard{ mutex };
                auto group_copy = std::vector<ui32>{};
                _copy_peers(group_copy);
                auto contains = std::ranges::find_if(group_copy, [&](auto t){ return t == joining_target; }) != group_copy.end();
                group_copy.push_back(owner);
                if (!contains)
                {
                    group_copy.push_back(joining_target);
                }
                return std::pair{ std::move(group_copy), contains };
            }
            auto is_multifocused(std::vector<ui32>& group_copy)
            {
                auto lock = std::lock_guard{ mutex };
                auto multifocused = group.size() > 1;
                if (multifocused)
                {
                    _copy_peers(group_copy);
                }
                return multifocused;
            }
            auto set_solo()
            {
                auto lock = std::lock_guard{ mutex };
                auto copy = std::vector<ui32>{};
                _copy_peers(copy);
                group = { owner };
                return copy;
            }
            auto update_group(std::span<ui32 const> target_list)
            {
                auto lock = std::lock_guard{ mutex };
                auto changed = group.empty();
                group = { target_list.begin(), target_list.end() };
                if (changed)
                {
                    _set_gear_focus(true);
                }
                return changed;
            }
            auto changed_os_focus(bool new_focus_state, std::vector<ui32>& group_copy)
            {
                auto lock = std::lock_guard{ mutex };
                auto was_unfocused = group.empty();
                auto switched = std::exchange(os_focused, new_focus_state) != new_focus_state;
                group_copy.clear();
                if (switched)
                {
                    _copy_peers(group_copy);
                    group_copy.push_back(owner);
                }
                return std::pair{ switched, was_unfocused };
            }
        };
        struct link : s11n, ui::input_fields_handler
        {
            using input_fields_handler::handle;

            winbase&        owner; // link: .
            ui::pipe&       intio; // link: .
            flag            alive; // link: .

            //todo use gear.m_sys
            input::sysmouse m = {}; // link: .
            input::syswinsz w = {}; // link: .
            input::sysclose c = {}; // link: .
            netxs::sptr<input::hids> gears; // link: .

            auto keybd(hids& gear, auto proc)
            {
                if (alive)
                {
                    auto lock = s11n::syskeybd.freeze();
                    lock.thing.set(gear);
                    lock.thing.sendfx([&](auto& block)
                    {
                        proc(block);
                    });
                }
            };
            auto keybd(auto&& data) { if (alive)                s11n::syskeybd.send(intio, data); }
            auto mouse(auto&& data) { if (alive)                s11n::sysmouse.send(intio, data); }
            auto winsz(auto&& data) { if (alive)                s11n::syswinsz.send(intio, data); }
            auto close(auto&& data) { if (alive.exchange(faux)) s11n::sysclose.send(intio, data); }
            auto fsmod(auto&& data) { if (alive)         data ? s11n::fullscrn.send(intio, gears->id)
                                                              : s11n::restored.send(intio, gears->id); }
            void direct(s11n::xs::bitmap_dtvt lock, view& data)
            {
                auto& bitmap = lock.thing;
                if (owner.reload == task::all || owner.fsmode == winstate::minimized) // We need full repaint.
                {
                    if (owner.fsmode == winstate::minimized) owner.redraw = true;
                    bitmap.get(data, s11n::nat, s11n::unk);
                    if (owner.waitsz == bitmap.image.size()) owner.waitsz = dot_00;
                }
                else
                {
                    owner.sync_blinky_mask();
                    auto update = [&](auto head, auto iter, auto tail)
                    {
                        if (owner.waitsz == bitmap.image.size()) owner.waitsz = dot_00;
                        if (owner.waitsz || owner.gridsz.x == 0 || owner.cellsz.x == 0) return;
                        auto offset = (si32)(iter - head);
                        auto length = (si32)(tail - iter);
                        auto origin = twod{ offset % owner.gridsz.x, offset / owner.gridsz.x } * owner.cellsz;
                        owner.fill_stripe(iter, tail, origin, offset);
                        // Calc dirty regions.
                        auto len_x = length * owner.cellsz.x;
                        auto width = owner.gridsz.x * owner.cellsz.x;
                        auto max_x = origin.x + len_x - 1;
                        auto end_x = max_x % width + 1;
                        auto end_y = origin.y + (max_x / width + 1) * owner.cellsz.y;
                        if (len_x > width)
                        {
                            auto dirty = rect{{ 0, origin.y }, { width, end_y - origin.y }};
                            dirty.coor += owner.blinky.allocated_area.coor;
                            owner.master.strike(dirty);
                        }
                        else
                        {
                            auto dirty = rect{ origin, { origin.x < end_x ? len_x : width - origin.x, owner.cellsz.y }};
                            dirty.coor += owner.blinky.allocated_area.coor;
                            owner.master.strike(dirty);
                            if (origin.x >= end_x)
                            {
                                auto remain = rect{{ 0, end_y - owner.cellsz.y }, { end_x, owner.cellsz.y }};
                                remain.coor += owner.blinky.allocated_area.coor;
                                owner.master.strike(remain);
                            }
                        }
                    };
                    bitmap.get(data, s11n::nat, s11n::unk, update);
                    netxs::set_flag<task::inner>(owner.reload);
                    owner.check_blinky();
                }
            }
            void handle(s11n::xs::img_list         lock)
            {
                s11n::receive_img(lock, [&](std::bitset<65536> const& touched_images)
                {
                    auto hit = owner.update_touched_images(touched_images);
                    if (hit)
                    {
                        netxs::set_flag<task::inner>(owner.reload);
                        owner.check_blinky();
                        if (faux) owner._print_dirty_regions("img_list");
                    }
                });
            }
            void handle(s11n::xs::remove_img_request  lock)
            {
                auto& image = lock.thing;
                s11n::remove_image_indexes(image.indexes, [&](std::bitset<65536> const& touched_images)
                {
                    owner.remove_image_bits(touched_images);
                    // Always re-render viewport because of layers, header/footer/tooltips.
                    netxs::set_flag<task::all>(owner.reload); // Trigger to redraw all to update unknown images.
                });
            }
            void handle(s11n::xs::update_img_request  lock)
            {
                auto& image_data = lock.thing;
                image_data.index &= 0xFFFF;
                if (image_data.index)
                {
                    auto images = cell::images(); // Lock.
                    auto is_remote = s11n::nat[0];
                    auto image_index = is_remote ? s11n::nat[image_data.index] : image_data.index;
                    if (auto image_ptr = images.map[image_index])
                    {
                        auto& image = *image_ptr;
                        auto layers_updated = image.set_changes(image_data.changed_bits, image_data.changes, owner.cellsz);
                        if (layers_updated)
                        {
                            s11n::translate_layers(images, image, is_remote);
                        }
                        if (owner.update_image_bits(image_index))
                        {
                            netxs::set_flag<task::inner>(owner.reload);
                            owner.check_blinky();
                            if (faux) owner._print_dirty_regions("update_img_request");
                        }
                    }
                }
            }
            void handle(s11n::xs::jgc_list         lock)
            {
                s11n::receive_jgc(lock);
                netxs::set_flag<task::all>(owner.reload); // Trigger to redraw all to update jumbo clusters.
            }
            void handle(s11n::xs::header_request   lock)
            {
                auto& item = lock.thing;
                auto header_utf8 = owner.base::riseup(tier::request, e2::form::prop::ui::header);
                s11n::header.send(intio, item.window_id, header_utf8);
            }
            void handle(s11n::xs::footer_request   lock)
            {
                auto& item = lock.thing;
                auto footer_utf8 = owner.base::riseup(tier::request, e2::form::prop::ui::footer);
                s11n::footer.send(intio, item.window_id, footer_utf8);
            }
            void handle(s11n::xs::header           lock)
            {
                auto& item = lock.thing;
                owner.base::riseup(tier::preview, e2::form::prop::ui::header, item.utf8);
            }
            void handle(s11n::xs::footer           lock)
            {
                auto& item = lock.thing;
                owner.base::riseup(tier::preview, e2::form::prop::ui::footer, item.utf8);
            }
            void handle(s11n::xs::tooltips         lock)
            {
                for (auto& tooltip : lock.thing)
                {
                    gears->tooltip.visible = tooltip.utf8.size();
                    if (gears->tooltip.visible)
                    {
                        gears->tooltip.set_text(tooltip.utf8, tooltip.fgc, tooltip.bgc);
                    }
                }
                owner.update_tooltip();
            }
            void handle(s11n::xs::clipdata         lock)
            {
                auto& item = lock.thing;
                if (item.form == mime::disabled) input::board::normalize(item);
                else                             item.set();
                owner.clipboard_set(item);
                auto crop = utf::trunc(item.utf8, owner.gridsz.y / 2); // Trim preview before sending.
                s11n::sysboard.send(intio, id_t{}, item.size, crop.str(), item.form);
            }
            void handle(s11n::xs::clipdata_request lock)
            {
                auto clipdata_lock = s11n::clipdata.freeze();
                owner.clipboard_get(clipdata_lock.thing);
                s11n::recycle_cliprequest(intio, clipdata_lock, lock);
            }
            //todo use xs::screenmode
            void handle(s11n::xs::fullscrn       /*lock*/)
            {
                if (owner.fsmode == winstate::maximized) owner.set_state(winstate::normal);
                else                                     owner.set_state(winstate::maximized);
            }
            void handle(s11n::xs::maximize       /*lock*/)
            {
                //todo diff fullscreen and maximized
                if (owner.fsmode == winstate::maximized) owner.set_state(winstate::normal);
                else                                     owner.set_state(winstate::maximized);
            }
            void handle(s11n::xs::minimize       /*lock*/)
            {
                if (owner.fsmode == winstate::minimized) owner.set_state(winstate::normal);
                else                                     owner.set_state(winstate::minimized);
            }
            void handle(s11n::xs::expose         /*lock*/)
            {
                owner.window_post_command(ipc::expose_win);
                //owner.base::enqueue([&](auto& /*boss*/)
                //{
                //    owner.base::riseup(tier::preview, e2::form::layout::expose);
                //});
            }
            void handle(s11n::xs::sysfocus         lock)
            {
                auto f = lock.thing;
                if constexpr (debug_foci) log("s11n::xs::sysfocus: f.state=%% ctrl_pressed()=%%", f.state, owner.ctrl_pressed());
                lock.unlock();
                auto guard = owner.sync(); // Guard the owner.This() call.
                auto owner_ptr = owner.This();
                if (f.state)
                {
                    if (owner.mfocus.any_focused()) // We are the focus tree endpoint.
                    {
                        owner.base::signal(tier::request, input::events::focus::add, { .gear_id = f.gear_id, .focus_type = f.focus_type });
                    }
                    //else
                    //{
                    //    owner.window_post_command(ipc::take_focus);
                    //}
                    if (f.focus_type == solo::on && !owner.ctrl_pressed()) // Set solo focus.
                    {
                        owner.window_post_command(ipc::solo_focus); // Request to drop all parallel foci.
                    }
                }
                else
                {
                    owner.window_pass_focus(); // Notify neighbors.
                    owner.base::signal(tier::request, input::events::focus::rem, { .gear_id = f.gear_id });
                    owner.window_focus_updated(); // Change z-order (switch to wm on x11).
                }
                owner.mfocus.set_gear_focus(f.state);
            }
            void handle(s11n::xs::syskeybd         lock)
            {
                auto keybd = lock.thing;
                lock.unlock();
                auto guard = owner.sync();
                auto& gear = *gears;
                gear.keybd::vkevent = owner.indexer.get_kbchord_hint(keybd.vkchord);
                gear.keybd::scevent = owner.indexer.get_kbchord_hint(keybd.scchord);
                gear.keybd::chevent = owner.indexer.get_kbchord_hint(keybd.chchord);
                keybd.syncto(gear);
                owner.base::signal(tier::release, input::events::keybd::post, gear);
            };
            void handle(s11n::xs::mouse_event      lock)
            {
                auto mouse = lock.thing;
                lock.unlock();
                auto guard = owner.sync();
                auto& gear = *gears;
                gear.set_multihome();
                auto basis = gear.owner.base::coor();
                owner.global(basis);
                gear.replay(owner, mouse.cause, mouse.coord - basis, mouse.click - basis, mouse.delta, mouse.buttons, mouse.bttn_id, mouse.dragged, mouse.ctlstat, mouse.whlfp, mouse.whlsi, mouse.hzwhl);
            }
            void handle(s11n::xs::warping          lock)
            {
                auto warp = lock.thing;
                lock.unlock();
                auto guard = owner.sync();
                owner.warp_window(warp.warpdata * owner.cellsz);
            }
            void handle(s11n::xs::logs             lock)
            {
                s11n::recycle_log(lock, os::process::id.second);
            }
            void handle(s11n::xs::sysclose       /*lock*/)
            {
                if constexpr (debug_foci) log("s11n::xs::sysclose");
                owner.window_shutdown();
                //owner.active.exchange(faux);
                //owner.stop(true);
            }
            void handle(s11n::xs::sysstart       /*lock*/)
            {
                //todo revise
                //owner.base::enqueue([&](auto& /*boss*/)
                //{
                //    owner.base::riseup(tier::release, e2::form::global::sysstart, 1);
                //});
            }
            void handle(s11n::xs::cwd            /*lock*/)
            {
                //todo revise
                //owner.base::enqueue([&, path = lock.thing.path](auto& /*boss*/)
                //{
                //    owner.base::riseup(tier::preview, e2::form::prop::cwd, path);
                //});
            }
            void handle(s11n::xs::gui_command      lock)
            {
                auto& gui_cmd = lock.thing;
                if (gui_cmd.cmd_id == syscmd::accesslock)
                {
                    if (gui_cmd.args.size())
                    {
                        gui_cmd.args[0] = 0;
                        s11n::gui_command.send(intio, gui_cmd);
                    }
                }
                else
                {
                    owner.sys_command(gui_cmd.cmd_id, gui_cmd.args);
                }
            }

            link(winbase& owner, ui::pipe& intio)
                : s11n{ *this },
                 input_fields_handler{ owner },
                 owner{ owner },
                 intio{ intio },
                 alive{ true },
                 gears{ owner.bell::create<hids>(owner, s11n::bitmap_dtvt.freeze().thing.image, true) }
            {
                auto& gear = *gears;
                m.gear_id = gear.id;
                w.gear_id = gear.id;
                m.enabled = input::hids::stat::ok;
                m.coordxy = { netxs::si16min, netxs::si16min };
                c.fast = true;
            }
        };

        cfg_t config; // winbase: User specified settings.
        title titles; // winbase: UI header/footer.
        focus wfocus; // winbase: UI focus.
        layer master; // winbase: Layer for Client.
        layer blinky; // winbase: Layer for blinking characters.
        layer header; // winbase: Layer for Header.
        layer footer; // winbase: Layer for Footer.
        layer tooltip_layer; // winbase: Layer for Tooltip.
        std::array<std::reference_wrapper<layer>, 5> layers = // gcc requires double braces on x32 platforms.
        {{
            master,
            blinky,
            footer,
            header,
            tooltip_layer,
        }};
        fonts fcache; // winbase: Font cache.
        glyph gcache; // winbase: Glyph cache.
        blink blinks; // winbase: Blinking layer state.
        twod& cellsz; // winbase: Cell size in pixels.
        si32  origsz; // winbase: Original cell size in pixels.
        fp32  height; // winbase: Cell height in fp32 pixels.
        twod  gripsz; // winbase: Resizing grips size in pixels.
        twod  gridsz; // winbase: Window grid size in cells.
        dent  border; // winbase: Border around window for resizing grips (dent in pixels).
        shad  shadow; // winbase: Shadow generator.
        grip  szgrip; // winbase: Resizing grips UI-control.
        twod  waitsz; // winbase: Window is waiting resize acknowledge.
        fp2d  mcoord; // winbase: Mouse cursor coord.
        bool  inside; // winbase: Mouse is inside the client area.
        bool  seized; // winbase: Mouse is locked inside the client area.
        bool  mhover; // winbase: Mouse hover.
        bool  moving; // winbase: Mouse is in dragging window state.
        bool  redraw; // winbase: Window canvas is out of sync during minimization.
        flag  isbusy; // winbase: Window is awaiting update.
        si32  reload; // winbase: Window update bitfield.
        si32  fsmode; // winbase: Window mode.
        rect  normsz; // winbase: Normal mode window area backup.
        twod  fullcs; // winbase: Cell size for fullscreen mode.
        twod  normcs; // winbase: Cell size for normal mode.
        face  h_grid; // winbase: Header layer cell grid.
        face  f_grid; // winbase: Footer layer cell grid.
        face  tooltip_grid; // winbase: Tooltip layer cell grid.
        rect  grip_l; // winbase: Resizing grips left segment area.
        rect  grip_r; // winbase: Resizing grips right segment area.
        rect  grip_t; // winbase: Resizing grips top segment area.
        rect  grip_b; // winbase: Resizing grips bottom segment area.
        si32  keymod; // winbase: Keyboard modifiers state.
        si32  heldby; // winbase: Mouse capture owners bitfield.
        fp32  whlacc; // winbase: Mouse wheel accumulator.
        fp32  wdelta; // winbase: Mouse wheel OS-wise setting.
        foci  mfocus; // winbase: GUI multi-focus control.
        regs  fields; // winbase: Text input field list.
        link  stream; // winbase: DirectVT event proxy.
        kmap  chords; // winbase: Pressed key table (key chord).
        si32  last_deadkey_vkey = {}; // winbase: Virtual code for deadkey tracking.
        ui32  xlayout; // winbase: Current keyboard layout (HKL).
        arch  hkl_latin; // winbase: User's latin-based keyboard layout.
        si32  layout_hint; // winbase: Layout hint for key lookup.
        bool  has_layout{}; // winbase: Flag indicating whether keyboard layouts are loaded.
        bool  ontop_state{ faux }; // winbase: Always on-top state.
        si32  prev_window_state{ winstate::normal }; // winbase: The previous window state to restore from the minimized state.
        bool  activated_by_ctrl_click{}; // winbase: Window just received a multi-focus offer (to filter any first Ctrl+AnyClick inside the just focused window).
        std::vector<ui32> focus_group_copy; // winbase: Cache of the focused target list.

        winbase(auth& indexer, cfg_t& config, twod grip_cell)
            : base{ indexer },
              config{ config },
              titles{ *this, "", "", faux },
              wfocus{ *this, ui::pro::focus::mode::relay },
              fcache{ config.font_names, config.font_axes, config.cell_height },//, [&]{ netxs::set_flag<task::all>(reload); window_post_command(ipc::no_command); } },
              gcache{ fcache, config.antialiasing },
              blinks{ .init = config.blink_rate },
              cellsz{ fcache.cellsize },
              origsz{ fcache.cellsize.y },
              height{ (fp32)cellsz.y },
              gripsz{ grip_cell * cellsz },
              border{ gripsz.x, gripsz.x, gripsz.y, gripsz.y },
              shadow{ 0.44f/*bias*/, 116.5f/*alfa*/, gripsz.x, dot_00, dot_11, cell::shaders::full },
              inside{ faux },
              seized{ faux },
              mhover{ faux },
              moving{ faux },
              redraw{ faux },
              isbusy{ faux },
              reload{ task::all },
              fsmode{ winstate::undefined },
              fullcs{ cellsz },
              normcs{ cellsz },
              keymod{ 0x0 },
              heldby{ 0x0 },
              whlacc{ 0.f },
              wdelta{ 24.f },
              stream{ *this, *os::dtvt::client },
              xlayout{},
              hkl_latin{ (ui32)-1 },
              layout_hint{ -1 }
        { }

        virtual bool layer_create(layer& s, twod win_coord = {}, twod grid_size = {}, dent border_dent = {}, twod cell_size = {}) = 0;
        //virtual void layer_delete(layer& s) = 0;
        virtual void layers_move() = 0;
        virtual void layers_present() = 0;
        virtual void layer_sync_bits(layer& s, rect area, bool zeroize = faux) = 0;
        virtual void layer_timer_start(layer& s, span elapse, ui32 eventid) = 0;
        virtual void layer_timer_stop(layer& s, ui32 eventid) = 0;

        virtual si32 keybd_read_state() = 0;
        virtual si32 keybd_test_state() = 0;
        virtual void keybd_turn_layout(ui32 hkl) = 0;
        virtual void keybd_sync_layout()
        {
            auto& gear = *stream.gears;
            auto temp = std::exchange(gear.payload, input::keybd::type::kblayout);
            gear.xlayout = xlayout;
            chords.reset(gear, faux); // faux: Keep pressed key state.
            stream_keybd(gear);
            gear.payload = temp;
            if constexpr (debugmode) log("Sync kb layout: xlayout=%%", utf::to_hex(xlayout));
        }
        virtual void keybd_load_vkstat(view new_vkstat) = 0;
        virtual void keybd_read_vkstat() = 0;
        virtual void keybd_wipe_vkstat() = 0;
        virtual void keybd_print_vkstat(text s) = 0;
        virtual void keybd_sync_shift(bool async) = 0;
        virtual view keybd_view_vkstat() = 0;
        virtual bool keybd_test_toggled(si32 virtcod) = 0;
        virtual bool keybd_read_pressed(si32 virtcod, si32 key_all = 0) = 0;
        virtual bool keybd_test_pressed(si32 virtcod, si32 keycode = 0) = 0;
        virtual bool keybd_test_pressed_ex(si32 virtcod, si32 keycode = 0) = 0;
        virtual si32 keybd_conv_keyid2media(si32 keyid) = 0;
        virtual si32 keybd_conv_media2keyid(si32 mediakey) = 0;
        virtual bool keybd_read_media(si16 cmd, ui16 uDevice, ui16 dwKeys) = 0;

        virtual void mouse_capture_impl() = 0;
        virtual void mouse_release_impl() = 0;
        virtual bool mouse_catch_outside(si32 button_id) = 0;
        virtual fp2d mouse_get_pos() = 0;

        virtual void window_set_title(view utf8) = 0;
        virtual void window_sync_taskbar(si32 new_state) = 0;
        virtual rect window_get_fs_area(rect window_area) = 0;
        virtual bool window_post_message(arch target, si32 command, view block = {}) = 0;
        virtual void window_post_command(arch target, si32 command, arch lParam = {}) = 0;
        virtual cont window_recv_command(arch lParam) = 0;
        virtual void window_message_pump() = 0;
        virtual void window_initialize() = 0;
        virtual void window_shutdown() = 0;
        virtual void window_cleanup() = 0;
        virtual void window_make_foreground(ui32 target_id) = 0;
        virtual void window_make_focused_impl() = 0;
        virtual void window_make_exposed() = 0;
        virtual void window_make_topmost(bool) = 0;
        virtual void window_focus_updated() {}
        virtual ui32 window_get_focused() = 0;

        virtual void clipboard_set(input::clipdata& clipdata) = 0;
        virtual void clipboard_get(input::clipdata& /*clipdata*/) {}
        virtual void sync_os_settings() = 0;

        void window_make_focused()
        {
            if constexpr (debug_foci) log("WM_ACTIVATEAPP: window_make_focused() os_focused=%% window_get_focused()=%%", mfocus.is_os_focused(), utf::to_hex_0x(master.hWnd));
            window_make_focused_impl();
        }
        void window_pass_focus()
        {
            if constexpr (debug_foci) log("window_pass_focus(): master.hWnd=%%", utf::to_hex_0x(master.hWnd));
            auto local_target = (ui32)master.hWnd;
            auto [focus_group, os_focused] = mfocus.full_erase_and_copy(local_target);
            if (os_focused)
            {
                mouse_release();
            }
            if constexpr (debug_foci) log("  focus_group.size()=%% os_focused=%%", focus_group.size(), os_focused);
            if (focus_group.size())
            {
                send_free_focus(focus_group, local_target); // Update neighbors.
                if (os_focused) // Handoff OS focus to the new focus owner.
                {
                    auto new_focus_owner = focus_group.back();
                    if constexpr (debug_foci) log("  Handoff OS focus to the new focus owner ", utf::to_hex_0x(new_focus_owner));
                    window_make_foreground(new_focus_owner);
                }
            }
        }
        bool mouse_captured()
        {
            return heldby;
        }
        void mouse_capture(si32 captured_by)
        {
            if (!std::exchange(heldby, heldby | captured_by))
            {
                mouse_capture_impl();
                if constexpr (debug_foci) log("captured by ", captured_by == by::mouse ? "mouse" : "keybd");
            }
        }
        void mouse_release(si32 captured_by = -1)
        {
            if (std::exchange(heldby, heldby & ~captured_by) && !heldby)
            {
                if constexpr (debug_foci) log("released by ", captured_by == by::mouse ? "mouse" : captured_by == by::keybd ? "keybd" : "system");
                mouse_release_impl();
            }
        }
        void mouse_normalize_wheeldt(fp32& wheelfp)
        {
            wheelfp /= wheel_delta_base / wdelta; // Disable system-wide acceleration.
        }
        void window_post_command(si32 command)
        {
            if (master.hWnd) window_post_command(master.hWnd, command);
        }
        auto get_mods_state()
        {
            return mfocus.is_os_focused() ? keymod : keybd_read_state();
        }
        bool ctrl_pressed()
        {
            return keybd_test_pressed_ex(vkey::lctrl, input::key::LeftCtrl) || keybd_test_pressed_ex(vkey::rctrl, input::key::RightCtrl);
        }
        auto lbutton_pressed()
        {
            return keybd_read_pressed(vkey::lbutton);
        }
        void output(view data)
        {
            stream.intio.send(data);
        }
        void sync_pixel_layout()
        {
            grip_l = rect{{ 0                            , gripsz.y }, { gripsz.x, master.effective_area.size.y - gripsz.y * 2}};
            grip_r = rect{{ master.effective_area.size.x - gripsz.x, gripsz.y }, grip_l.size };
            grip_t = rect{{ 0, 0                                    }, { master.effective_area.size.x, gripsz.y }};
            grip_b = rect{{ 0, master.effective_area.size.y - gripsz.y        }, grip_t.size };
            auto header_height = h_grid.size().y * cellsz.y;
            auto footer_height = f_grid.size().y * cellsz.y;
            header.effective_area = blinky.effective_area + dent{ 0, 0, header_height, -blinky.effective_area.size.y } + shadow_dent;
            header.effective_area.coor.y -= shadow_dent.b;
            footer.effective_area = blinky.effective_area + dent{ 0, 0, -blinky.effective_area.size.y, footer_height } + shadow_dent;
            footer.effective_area.coor.y += shadow_dent.t;
        }
        void reset_blinky()
        {
            if (mfocus.focused() && blinky.live) // Hide blinking layer to avoid visual desync.
            {
                blinky.hide();
                layers_move();
                blinky.show();
            }
        }
        void sync_cellsz()
        {
            fullcs = cellsz;
            if (fsmode != winstate::maximized) normcs = cellsz;
        }
        void change_cell_size(bool forced = true, fp32 dy = {}, twod resize_center = {})
        {
            if (std::exchange(height, std::clamp(height + dy, 2.f, 256.f)) == height && !forced) return;
            reset_blinky();
            auto grip_cell = gripsz / cellsz;
            fcache.set_cellsz((si32)height);
            gcache.reset();
            gripsz = grip_cell * cellsz; // cellsz was updated in fcache.
            shadow.generate(0.44f/*bias*/, 116.5f/*alfa*/, gripsz.x, dot_00, dot_11, cell::shaders::full);
            if (fsmode == winstate::maximized)
            {
                auto over_sz = master.effective_area.size % cellsz;
                auto half_sz = over_sz / 2;
                border = { half_sz.x, over_sz.x - half_sz.x, half_sz.y, over_sz.y - half_sz.y };
                size_window();
            }
            else
            {
                border = { gripsz.x, gripsz.x, gripsz.y, gripsz.y };
                auto new_size = gridsz * cellsz + border;
                auto old_size = master.effective_area.size;
                auto xy_delta = resize_center - resize_center * new_size / std::max(dot_11, old_size);
                master.effective_area.coor += xy_delta;
                master.effective_area.size = new_size;
                blinky.effective_area = master.effective_area - border;
                sync_pixel_layout();
            }
            netxs::set_flag<task::all>(reload);
        }
        void set_aa_mode(bool mode)
        {
            log("%%AA mode %state%", prompt::gui, mode ? "enabled" : "disabled");
            gcache.aamode = mode;
            gcache.reset();
            netxs::set_flag<task::all>(reload);
        }
        void update_header()
        {
            page_to_grid(faux, h_grid, titles.head_page, cell::shaders::contrast, { gridsz.x, dot_mx.y });
            sync_pixel_layout();
            netxs::set_flag<task::header>(reload);
        }
        void update_footer()
        {
            page_to_grid(faux, f_grid, titles.foot_page, cell::shaders::contrast, { gridsz.x, dot_mx.y });
            sync_pixel_layout();
            netxs::set_flag<task::footer>(reload);
        }
        void update_tooltip()
        {
            auto& tooltip = stream.gears->tooltip;
            auto  tooltip_clrs = cell{}.bgc(tooltip.default_bgc).fgc(tooltip.default_fgc);
            auto [render_sptr, tooltip_offset] = tooltip.get_render_sptr_and_offset(tooltip_clrs);
            if (render_sptr)
            {
                auto& tooltip_page = *render_sptr;
                auto margins = dent{ dot_11 }; // Shadow around tooltip.
                page_to_grid(true, tooltip_grid, tooltip_page, cell::shaders::fuse, dot_mx, margins);
                tooltip_layer.effective_area.coor = mcoord + (tooltip_offset - margins.corner()) * cellsz;
                tooltip_layer.effective_area.size = tooltip_grid.size() * cellsz;
                tooltip_layer.show();
            }
            else
            {
                tooltip_layer.hide();
            }
            netxs::set_flag<task::tooltip>(reload);
        }
        void set_font_list(auto& flist)
        {
            log("%%Font list changed: ", prompt::gui, flist);
            fcache.set_fonts(flist, faux);
            change_cell_size(true);
        }
        auto move_window(twod delta)
        {
            for (auto& l : layers)
            {
                auto& s = l.get();
                s.effective_area.coor += delta;
            }
            netxs::set_flag<task::moved>(reload);
        }
        void drop_grips()
        {
            if (szgrip.seized) // drag stop
            {
                szgrip.drop();
                netxs::set_flag<task::grips>(reload);
            }
        }
        void set_state(si32 new_state, bool ignore_taskbar = faux)
        {
            if (fsmode == new_state && fsmode != winstate::normal) return; // Restore to normal if it was silently hidden by the system.
            if constexpr (debugmode) log("%%Set window to ", prompt::gui, new_state == winstate::maximized ? "maximized" : new_state == winstate::normal ? "normal" : "minimized", " state");
            auto old_state = std::exchange(fsmode, winstate::undefined);
            if (new_state != winstate::minimized) reset_blinky(); // To avoid visual desync.
            if (!ignore_taskbar) window_sync_taskbar(new_state); // Trigger WM_SETFOCUS on win32.
            fsmode = new_state;
            if (old_state == winstate::normal) normsz = master.effective_area;
            if (fsmode == winstate::normal)
            {
                for (auto p : { &master, &header, &footer }) p->show();
                if (blinks.poll) blinky.show();
                master.effective_area = normsz;
                if (auto celldt = (fp32)(normcs.y - cellsz.y))
                {
                    auto grip_cell = gripsz / cellsz;
                    auto prev_gripsz = grip_cell * normcs;
                    gridsz = (normsz.size - dent{ prev_gripsz.x, prev_gripsz.x, prev_gripsz.y, prev_gripsz.y }) / normcs; // Restore normal mode gridsz.
                    change_cell_size(faux, celldt);
                }
                else border = { gripsz.x, gripsz.x, gripsz.y, gripsz.y };
                size_window();
            }
            else if (fsmode == winstate::minimized)
            {
                window_pass_focus();
                do_drop_focus();
                mouse_leave(); // x11: hover_off is not triggered upon minimization on x11.
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    s.hide();
                }
            }
            else if (fsmode == winstate::maximized)
            {
                drop_grips();
                master.effective_area = window_get_fs_area(master.effective_area - border);
                header.hide();
                footer.hide();
                master.show();
                if (blinks.poll) blinky.show();
                if (auto celldt = (fp32)(fullcs.y - cellsz.y))
                {
                    change_cell_size(faux, celldt);
                }
                else
                {
                    auto over_sz = master.effective_area.size % cellsz;
                    auto half_sz = over_sz / 2;
                    border = { half_sz.x, over_sz.x - half_sz.x, half_sz.y, over_sz.y - half_sz.y };
                    size_window();
                }
            }
            if (old_state != fsmode)
            {
                stream.fsmod(fsmode == winstate::maximized);
                if (redraw && old_state == winstate::minimized) // Redraw all to restore after minimization.
                {
                    redraw = faux;
                    netxs::set_flag<task::all>(reload);
                }
            }
        }
        void restore_if_minimized() // Restore focused window.
        {
            // Sync with dtvt-reader stream. WM_ACTIVATEAPP:->window_make_focused()->restore_if_minimized().
            //auto lock = bell::sync(); // Deadlock on WM_WINDOWPOSCHANGED:->check_window()->restore_if_minimized().
            if (fsmode == winstate::minimized) // We are restoring from an implicit minimized state.
            {
                auto restored_state = std::exchange(prev_window_state, winstate::normal);
                set_state(restored_state);
                window_make_topmost(ontop_state); // Restore AlwaysOnTop state.
            }
        }
        void check_window(twod coor)
        {
            if (coor != layer::hidden) restore_if_minimized(); // Restore unfocused window.
            if (fsmode != winstate::normal) return;
            if (coor == layer::hidden) // We are going to an implicit hidden state caused by Win+D or so.
            {
                log("%%Set window to minimized state (implicit)", prompt::gui);
                prev_window_state = std::exchange(fsmode, winstate::minimized);
                if (prev_window_state == winstate::normal) normsz = master.effective_area;
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    s.hide();
                }
            }
            else if (auto delta = coor - master.effective_area.coor)
            {
                base::enqueue([&, delta](auto& /*boss*/) // Perform corrections.
                {
                    move_window(delta);
                });
            }
        }
        void fit_to_displays(rect& layer_area, dent contour = {})
        {
            auto fs_area = window_get_fs_area(master.allocated_area) + contour;
            fs_area.size = std::max(dot_00, fs_area.size - layer_area.size);
            layer_area.coor = fs_area.clamp(layer_area.coor);
        }
        void check_fsmode()
        {
            if (fsmode == winstate::undefined) return;
            auto unsync = true;
            if (auto lock = bell::try_sync()) // Try to sync with ui thread for fast checking.
            {
                if (fsmode == winstate::maximized)
                {
                    auto fs_area = window_get_fs_area(master.effective_area);
                    unsync = fs_area != master.effective_area;
                }
                else if (fsmode == winstate::normal)
                {
                    auto avail_area = window_get_fs_area(rect{ -dot_mx / 2, dot_mx });
                    unsync = !avail_area.trim(master.effective_area);
                }
                else unsync = faux;
            }
            if (unsync) base::enqueue([&](auto& /*boss*/) // Perform corrections.
            {
                if (fsmode == winstate::maximized)
                {
                    auto fs_area = window_get_fs_area(master.effective_area);
                    if (fs_area != master.effective_area)
                    {
                        auto avail_area = window_get_fs_area(rect{ -dot_mx / 2, dot_mx });
                        avail_area.size -= std::min(avail_area.size, normsz.size);
                        normsz.coor = avail_area.clamp(normsz.coor);
                        set_state(winstate::normal);
                    }
                }
                else if (fsmode == winstate::normal)
                {
                    auto avail_area = window_get_fs_area(rect{ -dot_mx / 2, dot_mx });
                    if (!avail_area.trim(master.effective_area))
                    {
                        auto area = master.effective_area;
                        avail_area.size -= std::min(avail_area.size, area.size);
                        auto delta = avail_area.clamp(area.coor) - area.coor;
                        move_window(delta);
                        sync_pixel_layout(); // Align grips and shadow.
                    }
                }
                if (fsmode != winstate::minimized)
                {
                    for (auto& l : layers)
                    {
                        auto& s = l.get();
                        s.allocated_area.coor = dot_mx; // Windows moves our windows the way it wants, breaking the layout.
                        s.presented_area.coor = dot_mx; // Windows moves our windows the way it wants, breaking the layout.
                    }
                    netxs::set_flag<task::moved>(reload);
                }
                update_gui();
            });
        }
        void page_to_grid(bool update_all, ui::face& target_grid, ui::page& source_page, auto fuse, twod grid_size, dent margins = {})
        {
            target_grid.get_page_size(source_page, grid_size, update_all);
            target_grid.size(grid_size + margins);
            target_grid.wipe();
            target_grid.mgn(margins);
            target_grid.cup(dot_00);
            target_grid.output(source_page, fuse);
        }
        void size_window(twod size_delta = {})
        {
            //todo revise
            master.effective_area.size += size_delta;
            blinky.effective_area = master.effective_area - border;
            gridsz = std::max(dot_11, blinky.effective_area.size / cellsz);
            auto sizechanged = stream.w.winsize != gridsz;
            blinky.effective_area.size = gridsz * cellsz;
            master.effective_area = blinky.effective_area + border;
            if (fsmode != winstate::maximized)
            {
                page_to_grid(faux, h_grid, titles.head_page, cell::shaders::contrast, { gridsz.x, dot_mx.y });
                page_to_grid(faux, f_grid, titles.foot_page, cell::shaders::contrast, { gridsz.x, dot_mx.y });
                sync_pixel_layout();
            }
            if (sizechanged)
            {
                netxs::set_flag<task::all>(reload);
                waitsz = gridsz;
                stream.w.winsize = gridsz;
                stream.winsz(stream.w); // And wait for reply to resize and redraw.
            }
            else netxs::set_flag<task::sized>(reload);
        }
        auto resize_window(twod size_delta)
        {
            auto old_client = blinky.effective_area;
            auto new_gridsz = std::max(dot_11, (old_client.size + size_delta) / cellsz);
            size_delta = new_gridsz * cellsz - old_client.size;
            if (size_delta)
            {
                size_window(size_delta);
            }
            return size_delta;
        }
        dent warp_window(dent warp_delta)
        {
            auto old_client = blinky.effective_area;
            auto new_client = old_client + warp_delta;
            auto new_gridsz = std::max(dot_11, new_client.size / cellsz);
            auto size_delta = new_gridsz * cellsz - old_client.size;
            auto coor_delta = new_client.coor - old_client.coor;
            if (size_delta || coor_delta)
            {
                size_window(size_delta);
                move_window(coor_delta);
            }
            return master.effective_area - old_client;
        }
        bool hit_grips()
        {
            if (fsmode == winstate::maximized || szgrip.zoomon) return faux;
            auto inner_rect = blinky.effective_area;
            auto outer_rect = master.effective_area;
            auto hit = szgrip.seized || (mhover && outer_rect.hittest(mcoord) && !inner_rect.hittest(mcoord));
            return hit;
        }
        void draw_grips()
        {
            if (fsmode == winstate::maximized) return;
            static auto trans = argb::active_transparent;
            static auto shade = 0x5F'3f'3f'3f;
            static auto black = 0x3F'00'00'00;
            auto canvas = master.data;
            canvas.move(dot_00);
            auto outer_rect = canvas.area();
            auto inner_rect = outer_rect - border;
            auto fill_grips = [&](rect area, auto fx)
            {
                for (auto g_area : { grip_l, grip_r, grip_t, grip_b })
                {
                    if (auto r = g_area.trim(area)) fx(canvas, r);
                }
            };
            fill_grips(outer_rect, [](auto& canvas, auto r){ netxs::onrect(canvas, r, cell::shaders::full(trans)); });
            if (hit_grips())
            {
                auto s = szgrip.sector;
                auto [side_x, side_y] = szgrip.layout(outer_rect);
                auto dent_x = dent{ s.x < 0, s.x > 0, s.y > 0, s.y < 0 };
                auto dent_y = dent{ s.x > 0, s.x < 0, 1, 1 };
                auto shade2 = shade + 0x00'09'09'09 * std::popcount((ui32)stream.m.buttons);
                fill_grips(side_x, [&](auto& canvas, auto r)
                {
                    netxs::onrect(canvas, r, cell::shaders::full(shade2));
                    netxs::misc::cage(canvas, side_x, dent_x, cell::shaders::full(black)); // 1-px dark contour around.
                });
                fill_grips(side_y, [&](auto& canvas, auto r)
                {
                    netxs::onrect(canvas, r, cell::shaders::full(shade2));
                    netxs::misc::cage(canvas, side_y, dent_y, cell::shaders::full(black)); // 1-px dark contour around.
                });
                if (side_x.size.x > inner_rect.size.x) // Horizontal hanging end.
                {
                    auto trim_rect = side_y;
                    trim_rect.coor.x += (inner_rect.size.x + trim_rect.size.x) * s.x;
                    auto hanging_rect = side_x.trim(trim_rect);
                    auto dent_h = dent{ 0, 0, s.y < 0, s.y > 0 };
                    netxs::misc::cage(canvas, hanging_rect, dent_h, cell::shaders::full(black)); // 1-px dark contour around.
                }
                if (side_y.size.y > inner_rect.size.y + side_x.size.y) // Vertical hanging end.
                {
                    auto trim_rect = rect{{ outer_rect.coor.x, side_x.coor.y }, { outer_rect.size.x, side_x.size.y }};
                    trim_rect.coor.y += (inner_rect.size.y + trim_rect.size.y) * s.y;
                    auto hanging_rect = side_y.trim(trim_rect);
                    auto dent_v = dent{ s.x < 0, s.x > 0, 0, 0 };
                    netxs::misc::cage(canvas, hanging_rect, dent_v, cell::shaders::full(black)); // 1-px dark contour around.
                }
            }
            if (!shadow.hide) fill_grips(outer_rect, [&](auto& canvas, auto r)
            {
                shadow.render(canvas, r, inner_rect, cell::shaders::alpha);
            });
            if (reload != task::all)
            {
                auto coor = master.allocated_area.coor;
                for (auto g_area : { grip_l, grip_r, grip_t, grip_b })
                {
                    //todo push diffs only
                    g_area.coor += coor;
                    master.sync.push_back(g_area);
                }
            }
        }
        template<class T = noop>
        void draw_cell_with_cursor(auto& canvas, rect placeholder, cell c, T&& blink_canvas = {})
        {
            //todo hilight grapheme cluster.
            auto style = c.cur();
            auto [bgcolor, fgcolor] = c.cursor_color();
            auto width = std::max(1, (si32)std::round(cellsz.x / 8.f));
            if (!bgcolor || bgcolor == argb::default_color) bgcolor = { c.bgc().luma() < 192 ? tint::purewhite : tint::pureblack };
            if (!fgcolor || fgcolor == argb::default_color) fgcolor = { bgcolor.luma() < 192 ? tint::purewhite : tint::pureblack };
            if (style == text_cursor::block)
            {
                c.fgc(fgcolor).bgc(bgcolor);
                gcache.draw_cell(canvas, placeholder, c, blink_canvas);
            }
            else if (style == text_cursor::I_bar)
            {
                gcache.draw_cell(canvas, placeholder, c, blink_canvas);
                placeholder.size.x = width;
                //todo draw glyph inside the cursor (respect blinking glyphs)
                //c.fgc(fgcolor).bgc(bgcolor);
                //gcache.draw_cell(canvas, placeholder, c, blink_canvas);
                netxs::onrect(canvas, placeholder, cell::shaders::full(bgcolor));
            }
            else if (style == text_cursor::underline)
            {
                gcache.draw_cell(canvas, placeholder, c, blink_canvas);
                placeholder.coor.y += cellsz.y - width;
                placeholder.size.y = width;
                c.fgc(fgcolor).bgc(bgcolor);
                //todo draw glyph inside the cursor (respect blinking glyphs)
                //gcache.draw_cell(canvas, placeholder, c, blink_canvas);
                netxs::onrect(canvas, placeholder, cell::shaders::full(bgcolor));
            }
        }
        void fill_grid(auto& canvas, auto& cellgrid, twod origin = {})
        {
            origin += canvas.coor();
            auto p = rect{ origin, cellsz };
            auto m = origin + cellgrid.size() * cellsz;
            for (auto& c : cellgrid)
            {
                if (c.cur()) draw_cell_with_cursor(canvas, p, c);
                else         gcache.draw_cell(canvas, p, c);
                p.coor.x += cellsz.x;
                if (p.coor.x >= m.x)
                {
                    p.coor.x = origin.x;
                    p.coor.y += cellsz.y;
                    if (p.coor.y >= m.y) break;
                }
            }
        }
        void sync_blinky_mask()
        {
            auto grid_volume = (arch)gridsz.x * gridsz.y;
            if (blinks.mask.size() != grid_volume)
            {
                blinks.mask.resize(grid_volume);
            }
        }
        // Note: Always do sync_blinky_mask() before calling fill_stripe.
        void fill_stripe(auto head, auto tail, twod start = {}, si32 offset = {})
        {
            auto prime_canvas = master.data;
            auto blink_canvas = blinky.data;
            auto origin = blink_canvas.coor();
            auto iter = blinks.mask.begin() + offset;
            auto p = rect{ origin + start, cellsz };
            auto m = origin + blink_canvas.size();
            while (head != tail)
            {
                auto& c = *head++;
                auto& b = *iter++;
                if (std::exchange(b, c.blk()) != b)
                {
                    if (b) blinks.poll++;
                    else
                    {
                        blinks.poll--;
                        netxs::onrect(blink_canvas, p, cell::shaders::wipe);
                        blinky.strike(p);
                    }
                }
                if (b) blinky.strike(p);
                if (c.cur()) draw_cell_with_cursor(prime_canvas, p, c, blink_canvas);
                else         gcache.draw_cell(prime_canvas, p, c, blink_canvas);
                p.coor.x += cellsz.x;
                if (p.coor.x >= m.x)
                {
                    p.coor.x = origin.x;
                    p.coor.y += cellsz.y;
                    if (p.coor.y >= m.y) break;
                }
            }
        }
        void draw_grid(layer& s, auto& facedata, bool apply_contour = true) //todo just output ui::core
        {
            s.wipe();
            auto canvas = s.data;
            if (apply_contour)
            {
                fill_grid(canvas, facedata, shadow_dent.corner());
                netxs::misc::contour(canvas); // 1ms
            }
            else
            {
                auto area = facedata.area() - dent{ dot_11 };
                ui::pro::ghost::draw_shadow(area, facedata);
                fill_grid(canvas, facedata, dot_00);
            }
            s.strike<true>(canvas.area());
        }
        void check_blinky()
        {
            auto changed = std::exchange(blinks.show, !!blinks.poll) != blinks.show;
            if (changed)
            {
                if (blinks.poll)
                {
                    if (blinks.rate != span::zero()) layer_timer_start(master, blinks.rate, timers::blink);
                    else                             blinky.show();
                }
                else
                {
                    if (mfocus.focused() && blinky.live) blinky.hide();
                    layer_timer_stop(master, timers::blink);
                }
            }
        }
        bool _update_master_bitmap(auto pred)
        {
            auto bitmap_lock = stream.bitmap_dtvt.freeze();
            auto hit = faux;
            auto& bitmap = bitmap_lock.thing.image;
            auto head = bitmap.begin();
            auto iter = head;
            auto tail = bitmap.end();
            sync_blinky_mask();
            while (iter != tail) // Scan the bitmap_dtvt grid and mark all dirty regions.
            {
                auto& c = *iter;
                if (pred(c)) //todo optimize repeats
                {
                    auto offset = (si32)(iter - head);
                    auto origin = twod{ offset % gridsz.x, offset / gridsz.x } * cellsz;
                    fill_stripe(iter, iter + 1, origin, offset);
                    auto dirty = rect{ origin + blinky.allocated_area.coor, cellsz };
                    master.strike(dirty);
                    hit = true;
                }
                ++iter;
            }
            return hit;
        }
        bool remove_image_bits(std::bitset<65536> const& touched_images)
        {
            //todo Full redraw is required because of layers, header/footer/tooltips. Or we must scan all image layers, header/footer/tooltips.
            //auto hit = _update_master_bitmap([&](ui16 image_index)
            //{
            //    return touched_images[image_index];
            //});
            auto bitmap_lock = stream.bitmap_dtvt.freeze();
            auto hit = cell::remove_image_bits(bitmap_lock.thing.image, touched_images);
            return hit;
        }
        void _print_dirty_regions(view prefix)
        {
            auto t = text{};
            for (auto r : master.sync)
                t += utf::fprint("  %%;", r);
            log("%%: strike regions: ", prefix, t);
        }
        bool hit_layers(auto& images, ui16 image_index, auto pred)
        {
            auto hit = faux;
            if (auto image_ptr = images.map[image_index])
            {
                hit = image_ptr->hit_layers(pred);
            }
            return hit;
        }
        bool update_touched_images(std::bitset<65536> const& touched_images)
        {
            auto images = cell::images(); // Lock.
            auto hit = _update_master_bitmap([&](cell& c)
            {
                auto image_index = c.get_image_index();
                return touched_images[image_index] || hit_layers(images, image_index, [&](auto& layer){ return touched_images[layer.index]; });
            });
            return hit;
        }
        bool update_image_bits(ui16 updated_image_index)
        {
            auto images = cell::images(); // Lock.
            auto hit = _update_master_bitmap([&](cell& c)
            {
                auto image_index = c.get_image_index();
                return image_index == updated_image_index || hit_layers(images, image_index, [&](auto& layer){ return layer.index == updated_image_index; });
            });
            return hit;
        }
        void sync_bits(bool wipe_blinky)
        {
            //todo freeze the geometry under a mutex
            auto master_area = master.effective_area;
            auto header_area = header.effective_area;
            auto footer_area = footer.effective_area;
            auto blinky_area = blinky.effective_area;
            auto tooltip_layer_area = tooltip_layer.effective_area;
            layer_sync_bits(master, master_area);
            layer_sync_bits(blinky, blinky_area, wipe_blinky);
            layer_sync_bits(header, header_area);
            layer_sync_bits(footer, footer_area);
            layer_sync_bits(tooltip_layer, tooltip_layer_area);
        }
        void update_gui()
        {
            if (!reload || waitsz) return;
            auto what = std::exchange(reload, 0);
            sync_bits(blinks.poll && what == task::all); // Manually zeroize blinking canvas.
                 if (what == task::moved) layers_move();
            else if (what)
            {
                if (what == task::all)
                {
                    if (blinks.poll)
                    {
                        blinks.poll = 0;
                        blinks.mask.assign(gridsz.x * gridsz.y, 0);
                        blinky.strike<true>(blinky.allocated_area);
                    }
                    else // Keep blink mask size in sync.
                    {
                        blinks.mask.resize(gridsz.x * gridsz.y);
                    }
                    auto bitmap_lock = stream.bitmap_dtvt.freeze();
                    auto& grid = bitmap_lock.thing.image;
                    fill_stripe(grid.begin(), grid.end());
                    if (fsmode == winstate::maximized)
                    {
                        auto canvas = master.data;
                        netxs::misc::cage(canvas, canvas.area(), border, cell::shaders::full(argb{ tint::pureblack }));
                    }
                    master.strike<true>(master.allocated_area);
                    check_blinky();
                }
                if (fsmode == winstate::normal)
                {
                    if (what & (task::sized | task::hover | task::grips)) draw_grips(); // 0.150 ms
                    if (what & (task::sized | task::header)) draw_grid(header, h_grid);
                    if (what & (task::sized | task::footer)) draw_grid(footer, f_grid);
                }
                if (what & task::tooltip && tooltip_layer.live)
                {
                    auto contour = twod{ 0, cellsz.y / 2 };
                    fit_to_displays(tooltip_layer.allocated_area, dent{ contour });
                    draw_grid(tooltip_layer, tooltip_grid, faux);
                }
                layers_present();
            }
            isbusy.exchange(faux);
        }
        void zoom_by_wheel(fp32 wheelfp, bool enqueue)
        {
            if (master.effective_area.hittest(mcoord) && ctrl_pressed())
            {
                mouse_normalize_wheeldt(wheelfp); // Disable system-wide acceleration.
                if (whlacc * wheelfp < 0.f) whlacc = 0.f; // Reset accumulator if the wheeling direction has changed.
                whlacc += wheelfp;
                if (!isbusy.exchange(true))
                {
                    wheelfp = std::exchange(whlacc, 0.f);
                    auto zoom = [&, wheelfp, center = mcoord - master.effective_area.coor]
                    {
                        change_cell_size(faux, wheelfp, center);
                        sync_cellsz();
                        if (hit_grips())
                        {
                            auto inner_rect = blinky.effective_area;
                            auto coord = mouse_get_pos();
                            szgrip.calc(inner_rect, coord, border, dent{}, cellsz);
                        }
                        update_gui();
                    };
                    if (enqueue) base::enqueue([zoom](auto& /*boss*/){ zoom(); });
                    else         zoom();
                }
            }
        }
        void resize_by_grips(twod coord)
        {
            auto inner_rect = blinky.effective_area;
            auto zoom = ctrl_pressed();
            auto [preview_area, size_delta] = szgrip.drag(inner_rect, coord, border, zoom, cellsz);
            auto old_client = blinky.effective_area;
            auto new_gridsz = std::max(dot_11, (old_client.size + size_delta) / cellsz);
            size_delta = new_gridsz * cellsz - old_client.size;
            if (size_delta)
            {
                if (auto move_delta = szgrip.move(size_delta, zoom))
                {
                    move_window(move_delta);
                    sync_pixel_layout(); // Align grips and shadow.
                }
                resize_window(size_delta);
                szgrip.calc(inner_rect, coord, border, dent{}, cellsz);
            }
        }
        void mouse_wheel(fp32 delta, bool hz)
        {
            if (delta == 0) return;
            auto wheelfp = delta / wdelta; // Same code in system.hpp.
            if (whlacc * wheelfp < 0) whlacc = {}; // Reset accum if direction has changed.
            whlacc += wheelfp;
            auto wheelsi = (si32)whlacc;
            if (wheelsi) whlacc -= (fp32)wheelsi;

            if (inside)
            {
                stream.m.changed++;
                stream.m.timecod = datetime::now();
                stream.m.ctlstat = get_mods_state();
                stream.m.hzwheel = hz;
                stream.m.wheelfp = wheelfp;
                stream.m.wheelsi = wheelsi;
                stream.m.enabled = hids::stat::ok;
                stream.mouse(stream.m);
                stream.m.hzwheel = {};
                stream.m.wheelfp = {};
                stream.m.wheelsi = {};
            }
            else
            {
                zoom_by_wheel(wheelfp, true);
            }
        }
        void mouse_send_halt()
        {
            stream.m.changed++;
            stream.m.timecod = datetime::now();
            stream.m.enabled = hids::stat::halt;
            if (!mfocus.focused()) stream.m.ctlstat &= mods::NumLock | mods::CapsLock | mods::ScrollLock;
            if (std::exchange(stream.gears->tooltip.visible, faux)) // Hide all active tooltips on mouse leave.
            {
                update_tooltip();
            }
            stream.mouse(stream.m);
        }
        void mouse_leave()
        {
            mhover = faux;
            if (szgrip.leave()) netxs::set_flag<task::grips>(reload);
            mouse_send_halt();
        }
        void mouse_moved()
        {
            auto coord = mouse_get_pos();
            auto mbttns = stream.m.buttons;
            mhover = true;
            auto inner_rect = blinky.effective_area;
            auto ingrip = hit_grips();
            if (moving && !mbttns) // Don't allow to move GUI window without mouse button pressed (race condition, left mouse button sticks randomly when dragging GUI window).
            {
                moving = faux;
            }
            if ((!seized && ingrip) || szgrip.seized)
            {
                if (mbttns == bttn::right && fsmode == winstate::normal) // Move window.
                {
                    moving = true;
                }
                else if (mbttns == bttn::left) // Resize window.
                {
                    if (!szgrip.seized) // Drag start.
                    {
                        szgrip.grab(inner_rect, mcoord, border, cellsz);
                    }
                    mcoord = coord;
                    base::enqueue([&, coord](auto& /*boss*/)
                    {
                        resize_by_grips(coord);
                        //sync_pixel_layout(); //todo that won't fix it if the system itself shifted our layers // Align grips and shadows.
                        update_gui(); // Update resize-grips if size is not changed.
                    });
                    return;
                }
                else drop_grips();
            }
            if (!moving && !seized && szgrip.calc(inner_rect, coord, border, dent{}, cellsz))
            {
                netxs::set_flag<task::grips>(reload);
            }
            if (moving && fsmode == winstate::normal)
            {
                if (auto dxdy = coord - mcoord)
                {
                    mcoord = coord;
                    base::enqueue([&, dxdy](auto& /*boss*/)
                    {
                        //todo revise
                        //if (fsmode == winstate::maximized) set_state(winstate::normal);
                        move_window(dxdy);
                        sync_pixel_layout(); // Align grips and shadow.
                        update_gui();
                    });
                }
                return;
            }
            mcoord = coord;
            auto new_state = !szgrip.seized && (seized || (border.t ? inner_rect : inner_rect - dent{ 0,0,1,0 }).hittest(mcoord)); // Allow 1px border at the top of the maximized window.
            auto leave = std::exchange(inside, new_state) != inside;
            auto coordxy = fp2d{ mcoord - inner_rect.coor } / cellsz;
            auto changed = stream.m.coordxy(coordxy);
            if (inside)
            {
                if (changed)
                {
                    stream.m.changed++;
                    stream.m.timecod = datetime::now();
                    stream.m.ctlstat = get_mods_state();
                    stream.m.enabled = hids::stat::ok;
                    stream.mouse(stream.m);
                }
            }
            else
            {
                if (activated_by_ctrl_click)
                {
                    if constexpr (debug_foci) log("reset activated_by_ctrl_click by move (set faux)");
                    activated_by_ctrl_click = faux; // Reset it if mouse is outside the window.
                }
                if (leave) // Mouse leaves viewport.
                {
                    mouse_send_halt();
                }
            }
            if (!mbttns && (std::exchange(ingrip, hit_grips()) != ingrip || ingrip)) // Redraw grips when hover state changes.
            {
                netxs::set_flag<task::grips>(reload);
            }
        }
        void mouse_press(si32 button, bool pressed)
        {
            if (activated_by_ctrl_click) // Filter any first Ctrl+AnyClick inside the just focused window. The Ctrl+Click do unfocus if focused.
            {
                activated_by_ctrl_click = faux;
                if constexpr (debug_foci) log("reset activated_by_ctrl_click (set faux)");
                if (pressed && ctrl_pressed()) //keybd_read_pressed(vkey::ctrl)
                {
                    if constexpr (debug_foci) log("    group focus pressed");
                    return;
                }
            }
            if constexpr (debug_foci) log("--- mouse %% - ctrl_pressed()=%%", pressed ? "1" : "0", ctrl_pressed());
            auto inner_rect = blinky.effective_area;
            auto coord = mouse_get_pos();
            mcoord = coord;
            stream.m.coordxy = (mcoord - fp2d{ inner_rect.coor }) / cellsz;
            auto& mbttns = stream.m.buttons;
            if (!mbttns && !master.effective_area.hittest(coord)) // Drop AnyClick outside the yet focused window. To avoid clicking on an invisible text-desktop object (outside the viewport).
            {
                if constexpr (debug_foci) log(ansi::clr(yellowlt, "drop click"));
                return;
            }
            auto prev_state = std::exchange(mbttns, pressed ? mbttns | button : mbttns & ~button);
            auto changed = prev_state != mbttns;
            if (pressed)
            {
                if (!prev_state)
                {
                    mouse_capture(by::mouse);
                    if (inside) seized = true;
                }
            }
            else if (!mbttns)
            {
                mouse_release(by::mouse);
                seized = faux;
            }
            if (pressed)
            {
                //if (moving && prev_state) // Stop GUI window dragging if any addition mouse button pressed.
                //{
                //    moving = faux;
                //}
            }
            else
            {
                if (button == bttn::left) drop_grips();
                //moving = faux; // Stop GUI window dragging if any button released.
            }
            if (changed && hit_grips()) // Amplify grips on any mouse press.
            {
                netxs::set_flag<task::grips>(reload);
            }
            if (moving) // Don't report mouse clicks while dragging window.
            {
                if (!mbttns) // Update mouse cursor position after stop dragging window.
                {
                    moving = faux;
                    stream.m.changed++;
                    stream.m.timecod = datetime::now();
                    stream.m.ctlstat = get_mods_state();
                    stream.m.enabled = hids::stat::ok;
                    stream.mouse(stream.m);
                }
                return;
            }

            static auto dblclick = datetime::now() - 1s;
            if (changed && (seized || inside))
            {
                stream.m.changed++;
                stream.m.timecod = datetime::now();
                stream.m.ctlstat = get_mods_state();
                stream.m.enabled = hids::stat::ok;
                stream.mouse(stream.m);
            }
            else
            {
                if (!pressed && button == bttn::left) // Maximize window by dbl click on resizing grips.
                {
                    if (datetime::now() - dblclick < 500ms)
                    {
                        if (fsmode != winstate::minimized) set_state(fsmode == winstate::maximized ? winstate::normal : winstate::maximized);
                        dblclick -= 1s;
                    }
                    else
                    {
                        dblclick = datetime::now();
                    }
                }
            }
        }
        void stream_keybd(hids& gear)
        {
            gear.handled = {};
            gear.touched = {};
            gear.timecod = datetime::now();
            stream.keybd(gear, [&](auto& block)
            {
                if (mfocus.is_multifocused(focus_group_copy)) // Send keybd events to the focused group.
                {
                    auto vkstat_shadow = keybd_view_vkstat();
                    block += vkstat_shadow;
                    for (auto target : focus_group_copy)
                    {
                        if (!window_post_message(target, ipc::pass_input, block))
                        {
                            mfocus.erase_target(target); // Drop failed targets.
                        }
                    }
                    block.resize(block.size() - vkstat_shadow.size());
                }
                stream.intio.send(block);
            });
        }
        void keybd_test_ctrl()
        {
            if ((keymod & mods::anyCtrl) && mfocus.get_gear_focus()) // Capture mouse if Ctrl modifier is pressed (to catch Ctrl+AnyClick outside the window).
            {
                mouse_capture(by::keybd);
            }
            else
            {
                mouse_release(by::keybd);
            }
        }
        void keybd_send_state()
        {
            auto state = keybd_test_state();
            auto changed = std::exchange(keymod, state) != keymod;
            keybd_test_ctrl();
            auto& gear = *stream.gears;
            if ((changed || gear.ctlstat != keymod))
            {
                gear.ctlstat = keymod;
                if (stream.m.enabled == hids::stat::ok)
                {
                    stream.m.ctlstat = keymod;
                    stream.m.timecod = datetime::now();
                    stream.m.changed++;
                    stream.mouse(stream.m); // Fire mouse event to update kb modifiers.
                }
            }
            gear.payload = input::keybd::type::keypress;
            gear.extflag = {};
            gear.virtcod = {};
            gear.scancod = {};
            gear.keystat = {};
            gear.keycode = input::key::undef;
            gear.xlayout = xlayout;
            gear.shifted.clear();
            gear.unshift.clear();
            gear.cluster.clear();
            //keybd_print_vkstat("keybd_send_state");
            if (changed)
            {
                // Nothing to build -- no args for keybd_send_state().
                //chords.build(gear, [&](auto ext_vk, auto keyid){ return !keybd_test_pressed_ex(ext_vk, keyid); });
                stream_keybd(gear);
            }
        }
        bool keybd_send_state_to(ui32 target)
        {
            auto& gear = *stream.gears;
            gear.payload = input::keybd::type::keypress;
            gear.extflag = {};
            gear.virtcod = {};
            gear.scancod = {};
            gear.keystat = {};
            gear.keycode = input::key::undef;
            gear.xlayout = xlayout;
            gear.shifted.clear();
            gear.unshift.clear();
            gear.cluster.clear();
            gear.handled = {};
            gear.touched = {};
            gear.timecod = datetime::now();
            auto ok = faux;
            stream.keybd(gear, [&](auto& block)
            {
                auto vkstat_shadow = keybd_view_vkstat();
                block += vkstat_shadow;
                ok = window_post_message(target, ipc::pass_input, block);
                block.resize(block.size() - vkstat_shadow.size());
            });
            return ok;
        }
        void keybd_send_input(view utf8, byte payload_type)
        {
            auto& gear = *stream.gears;
            gear.payload = payload_type;
            gear.cluster = utf8;
            chords.reset(gear);
            stream_keybd(gear);
        }

        void ResetWheelAccumulator()
        {
            whlacc = {};
        }
        void IncreaseCellHeight(many const& args)
        {
            auto dir = args.size() ? netxs::any_get_or(args.front(), 0.f) : 0.f;
            change_cell_size(faux, dir);
            sync_cellsz();
        }
        void ResetCellHeight()
        {
            auto dy = origsz - cellsz.y;
            change_cell_size(faux, (fp32)dy, master.allocated_area.size / 2);
            sync_cellsz();
        }
        void ToggleFullscreenMode()
        {
            if (fsmode != winstate::minimized)
            {
                set_state(fsmode == winstate::maximized ? winstate::normal : winstate::maximized);
            }
        }
        void ToggleAntialiasingMode()
        {
            set_aa_mode(!gcache.aamode);
        }
        void RollFontList(many const& args)
        {
            if (fcache.families.empty()) return;
            auto dir = args.size() ? netxs::any_get_or<si32>(args.front()) : 0;
            auto& families = fcache.families;
            if (dir >= 0)
            {
                families.push_back(std::move(families.front()));
                families.pop_front();
            }
            else
            {
                families.push_front(std::move(families.back()));
                families.pop_back();
            }
            set_font_list(families);
        }
        void MoveWindow(many const& args)
        {
            if (args.size() != 2) return;
            if (auto delta = twod{ netxs::any_get_or(args[0]), netxs::any_get_or(args[1]) })
            {
                move_window(delta);
            }
        }
        void WarpWindow(many const& args)
        {
            if (args.size() != 4) return;
            auto warp = dent{ netxs::any_get_or(args[0]),
                              netxs::any_get_or(args[1]),
                              netxs::any_get_or(args[2]),
                              netxs::any_get_or(args[3]) };
            warp_window(warp * cellsz);
        }
        void FocusNextWindow(many const& args)
        {
            auto dir = args.size() ? netxs::any_get_or<si32>(args.front()) : 0;
            if (dir >= 0)
            {
                //todo implement
            }
            else
            {
                //todo implement
            }
        }
        void ZOrder(many const& args)
        {
            auto state = args.size() ? netxs::any_get_or(args.front(), zpos::plain) : zpos::plain;
            run_command(state ? ipc::make_ontop : ipc::set_normal);
        }

        void do_main_focus(std::span<ui32 const> target_list)
        {
            if constexpr (debug_foci) log(" do_main_focus(...send focus::set::on) target_list.size()=%%", target_list.size());
            if (target_list.empty()) return;
            auto changed = mfocus.update_group(target_list);
            if (changed)
            {
                if constexpr (debug_foci) log("  send focus::set::on");
                // Focus event must be enqueued. Key press events can precede focus events because they are sent synchronously.
                base::signal(tier::release, input::events::focus::set::on, { .gear_id = stream.gears->id, .focus_type = solo::on });
                window_focus_updated();
                if (!has_layout) // The first focus event - sync keybd layout.
                {
                    has_layout = true;
                    keybd_sync_layout();
                }
            }
        }
        void do_drop_focus()
        {
            if (mfocus.clear_and_is_os_focused())
            {
                auto temp = std::exchange(keymod, 0);
                keybd_send_state();
                keymod = temp;
            }
            else
            {
                keybd_wipe_vkstat();
                keybd_send_state();
            }
            if constexpr (debug_foci) log("  send focus::set::off");
            base::signal(tier::release, input::events::focus::set::off, { .gear_id = stream.gears->id });
            window_focus_updated();
        }
        void send_join_focus_excluding(std::span<ui32 const> target_list, ui32 target_window)
        {
            auto local_target = (ui32)master.hWnd;
            for (auto target : target_list)
            {
                if (target != local_target && target != target_window) // Excluding local and new target.
                {
                    window_post_command(target, ipc::join_focus, target_window);
                }
            }
        }
        void send_free_focus(std::span<ui32 const> target_list, ui32 drop_target)
        {
            auto local_target = (ui32)master.hWnd;
            for (auto target : target_list)
            {
                if (target == local_target)
                {
                    mfocus.erase_target(drop_target);
                }
                else
                {
                    window_post_command(target, ipc::free_focus, drop_target);
                }
            }
        }
        void send_drop_focus(std::span<ui32 const> target_list, bool inform_owner = true)
        {
            auto local_target = (ui32)master.hWnd;
            for (auto target : target_list)
            {
                if (target == local_target)
                {
                    if (inform_owner)
                    {
                        do_drop_focus();
                    }
                }
                else
                {
                    window_post_command(target, ipc::drop_focus);
                }
            }
        }
        ui32 run_command(arch command, arch lParam = {})
        {
            if constexpr (debug_foci) log("command: %% lParam=%%", ipc::str(command), utf::to_hex_0x(lParam));
            if (command == ipc::cmd_w_data)
            {
                if (!lParam) return 0u;
                auto data = window_recv_command(lParam);
                command = data.cmd;
                if constexpr (debug_foci) log("\tsubcommand: ", ipc::str(command));

                if (command == ipc::main_focus)
                {
                    auto target_list = std::span<ui32>{ (ui32*)data.ptr, data.len / sizeof(ui32) };
                    if constexpr (debug_foci)
                    {
                        auto s = "received focus_group:\n"s;
                        for (auto t : target_list) s += "  " + utf::to_hex_0x(t) + (t == master.hWnd ? " <- this\n" : "\n");
                        log<faux>(s);
                    }
                    do_main_focus(target_list);
                }
                else if (command == ipc::pass_input) // Keybd input and state.
                {
                    auto vkstat_shadow = keybd_view_vkstat();
                    auto input_data = qiew{ (char*)data.ptr, data.len - vkstat_shadow.size() }; // Keybd input.
                    auto state_data = qiew{ (char*)data.ptr + data.len - vkstat_shadow.size(), vkstat_shadow.size() }; // Keybd state.
                    keybd_load_vkstat(state_data); // Keybd state.
                    auto keybd = input::syskeybd{};
                    if (stream.gears)
                    if (keybd.load(input_data))
                    {
                        auto& gear = *stream.gears;
                        keymod = keybd.ctlstat;
                        stream.m.ctlstat = keymod;
                        keybd.syncto(gear);
                        gear.gear_id = gear.bell::id; // Restore gear id.
                        gear.touched = {};
                        if (xlayout != keybd.xlayout) // Forcibly switch keyboard layout.
                        {
                            keybd_turn_layout(keybd.xlayout);
                        }
                        stream.keybd(gear);
                    }
                }
                else
                {
                    command = 0;
                }
            }
            else if (command == ipc::join_focus)
            {
                mfocus.insert((ui32)lParam);
            }
            else if (command == ipc::free_focus)
            {
                mfocus.erase_target((ui32)lParam);
            }
            else if (command == ipc::drop_focus)
            {
                do_drop_focus();
            }
            else if (command == ipc::pass_focus)
            {
                if (auto new_focus_owner = (ui32)lParam)
                {
                    if (mfocus.erase_and_focused()) // Pass if focused.
                    {
                        mouse_release();
                        window_make_foreground(new_focus_owner);
                    }
                }
                else
                {
                    window_pass_focus();
                }
                do_drop_focus();
            }
            else if (command == ipc::solo_focus)
            {
                auto target_list = mfocus.set_solo();
                auto new_focus_owner = (ui32)master.hWnd;
                for (auto target : target_list)
                {
                    if (target != new_focus_owner)
                    {
                        window_post_command(target, ipc::pass_focus, new_focus_owner);
                    }
                }
            }
            //else if (command == ipc::take_focus)
            //{
            //    if constexpr (debug_foci) log(ansi::clr(greenlt, " ipc::take_focus"));
            //    window_make_focused();
            //}
            else if (command == ipc::expose_win)
            {
                window_make_exposed();
            }
            else if (command == ipc::wmsg_focus)
            {
                focus_event(lParam);
            }
            else if (command == ipc::make_ontop)
            {
                window_make_topmost(true);
            }
            else if (command == ipc::set_normal)
            {
                window_make_topmost(faux);
            }
            else
            {
                command = 0;
            }
            return (ui32)command;
        }
        bool refocus_inside_group(std::span<ui32 const> group_copy)
        {
            auto new_focused_id = window_get_focused();
            if constexpr (debug_foci) log("  lost focus: new_focused_id=%%", utf::to_hex_0x(new_focused_id));
            auto switch_inside_the_group = new_focused_id && std::ranges::find_if(group_copy, [&](auto t){ return t == new_focused_id; }) != group_copy.end();
            return switch_inside_the_group;
        }
        void focus_event(bool new_focus_state)
        {
            if constexpr (debug_foci)
            {
                auto new_focused_id = window_get_focused(); // Sometimes we have an unexpected focus state on win32.
                log(ansi::clr(yellowlt, utf::fprint("focus_event: new_focus_state=%% focused_id=%%", new_focus_state, utf::to_hex_0x(new_focused_id), new_focus_state != (new_focused_id == master.hWnd) ? ansi::clr(redlt, " unexpected focus state!") : ""s)));
            }
            auto [switched, was_unfocused] = mfocus.changed_os_focus(new_focus_state, focus_group_copy);
            if constexpr (debug_foci) log(ansi::clr(yellowlt, utf::fprint("  switched=%% was_unfocused=%%", switched, was_unfocused)));
            if (switched) // All focus operations must be enqueued.
            {
                if (new_focus_state)
                {
                    activated_by_ctrl_click = ctrl_pressed(); // Track if the focus is activated by the ctrl+click (don't use ctrl_pressed() because keymod is not updated yet).
                    if constexpr (debug_foci) log("  set focus: read_lbutton=%% test_lbutton=%% ctrl_pressed()=%%", keybd_read_pressed(vkey::lbutton), keybd_test_pressed(vkey::lbutton), ctrl_pressed());
                    if (was_unfocused)
                    {
                        restore_if_minimized();
                        do_main_focus(focus_group_copy);
                    }
                }
                else
                {
                    auto switch_inside_the_group = refocus_inside_group(focus_group_copy);
                    if constexpr (debug_foci)
                    {
                        auto s = utf::fprint("    switch to %% the group (size=%%):\n", switch_inside_the_group ? "inside" : "outside", focus_group_copy.size());
                        for (auto t : focus_group_copy) s += "    " + utf::to_hex_0x(t) + (t == master.hWnd ? " <- this\n" : "\n");
                        log<faux>(s);
                    }
                    if (!switch_inside_the_group && !was_unfocused/*if the focus was passed by us earlier*/)
                    {
                        send_drop_focus(focus_group_copy); // Send to all that the focus is going to lost.
                    }
                    else if (focus_group_copy.size() == 1)
                    {
                        if constexpr (debug_foci) log("  drop solo focus");
                        do_drop_focus();
                    }
                }
            }
            if (new_focus_state && ctrl_pressed()) // Case where the mouse hovers over the next group focused window.
            {
                mouse_capture(by::keybd); // ReCapture mouse if Ctrl modifier is pressed (to catch Ctrl+AnyClick outside the window).
            }
        }
        void timer_event(arch eventid)
        {
            if (eventid == timers::clipboard)
            {
                layer_timer_stop(master, timers::clipboard);
                sync_clipboard();
            }
            else if (eventid == timers::shiftkeys)
            {
                keybd_sync_shift(true);
                if (!(keymod & mods::anyShift)) // All shifts are released.
                {
                    layer_timer_stop(master, timers::shiftkeys);
                }
            }
            else if (eventid == timers::blink) base::enqueue([&](auto& /*boss*/)
            {
                if (fsmode == winstate::minimized) return;
                auto visible = blinky.live;
                if (mfocus.focused() && visible)
                {
                    blinky.hide();
                    netxs::set_flag<task::blink>(reload);
                }
                else if (!visible) // Do not blink without focus.
                {
                    blinky.show();
                    netxs::set_flag<task::blink>(reload);
                }
                update_gui();
            });
        }
        void sys_command(si32 menucmd, many args = {})
        {
            if (menucmd == syscmd::update && !reload) return;
            if (menucmd == syscmd::tunecellheight)
            {
                if (isbusy.exchange(true) || args.empty() || netxs::any_get_or(args.front(), 0.f) == 0.f)
                {
                    return;
                }
            }
            base::enqueue([&, menucmd, args](auto& /*boss*/)
            {
                //log("sys_command: menucmd=", utf::to_hex_0x(menucmd));
                switch (menucmd)
                {
                    case syscmd::maximize: set_state(fsmode == winstate::maximized ? winstate::normal : winstate::maximized); break;
                    case syscmd::minimize: set_state(winstate::minimized); break;
                    case syscmd::restore:  set_state(winstate::normal);    break;
                    //todo implement
                    //case syscmd::move:          break;
                    //case syscmd::monitorpower:  break;
                    case syscmd::close:           window_shutdown();        break;
                    case syscmd::resetwheelaccum: ResetWheelAccumulator();  break;
                    case syscmd::tunecellheight:  IncreaseCellHeight(args); break;
                    case syscmd::resetcellheight: ResetCellHeight();        break;
                    case syscmd::fullscreen:      ToggleFullscreenMode();   break;
                    case syscmd::toggleaamode:    ToggleAntialiasingMode(); break;
                    case syscmd::rollfontlist:    RollFontList(args);       break;
                    case syscmd::warpwindow:      WarpWindow(args);         break;
                    case syscmd::move:            MoveWindow(args);         break;
                    case syscmd::focusnextwindow: FocusNextWindow(args);    break;
                    case syscmd::zorder:          ZOrder(args);             break;
                }
                update_gui();
            });
        }
        void book_clipboard()
        {
            auto random_delay = 150ms + datetime::milliseconds(os::process::id.second) / 2; // Delay in random range from 150ms upto 650ms.
            layer_timer_start(master, random_delay, timers::clipboard);
        }
        void sync_clipboard()
        {
            os::clipboard::sync(master.hWnd, stream, stream.intio, gridsz);
        }
        void update_input_field_list(si32 acpStart, si32 acpEnd)
        {
            fields.clear();
            auto inputfield_request = ui::e2::command::request::inputfields.param({ .gear_id = stream.gears->id, .acpStart = acpStart, .acpEnd = acpEnd });
            stream.send_input_fields_request(*this, inputfield_request);
            // We can't sync with the ui here. This causes a deadlock.
            //auto inputfield_request = base::signal(tier::general, ui::e2::command::request::inputfields, { .gear_id = stream.gears->id, .acpStart = acpStart, .acpEnd = acpEnd }); // pro::focus retransmits as a tier::release for focused objects.
            fields = inputfield_request.wait_for();
            auto win_area = blinky.effective_area;
            if (fields.empty()) fields.push_back(win_area);
            else for (auto& f : fields)
            {
                f.size *= cellsz;
                f.coor *= cellsz;
                f.coor += win_area.coor;
            }
        }
        void connect()
        {
            sync_os_settings();
            if (!(layer_create(master, config.wincoord, config.gridsize, border, cellsz)
               && layer_create(blinky)
               && layer_create(header)
               && layer_create(footer)
               && layer_create(tooltip_layer)))
            {
                os::dtvt::flagsz = true;
                os::dtvt::flagsz.notify_all();
                return;
            }
            else
            {
                mfocus.owner = (ui32)master.hWnd;
                os::dtvt::gridsz = (master.effective_area.size - border) / std::max(cellsz, dot_11);
                os::dtvt::flagsz = true; // Notify app::shared::splice.
                os::dtvt::flagsz.notify_all();
                auto lock = bell::sync();

                //todo it doesn't work on win32 (deferred mediakey)
                //LISTEN(tier::release, input::events::keybd::any, gear)
                //{
                //    if (bell::protos(input::events::keybd::post))
                //    {
                //        if constexpr (debugmode) log("%% key: %% %%", gear.handled ? "Handled":"Unhandled", input::key::map::data(gear.keycode).name, gear.keystat == input::key::released ? "released" : "pressed");
                //        auto unhandled_key = !gear.handled
                //                            && gear.keystat != input::key::interrupted
                //                            && gear.payload == input::keybd::type::keypress
                //                            && gear.keystat == input::key::pressed;
                //        if (unhandled_key)
                //        {
                //            if (auto media_cmd = keybd_conv_keyid2media(gear.keycode))
                //            {
                //                auto dwKeys = ui16{};
                //                auto wParam = (WPARAM)master.hWnd;
                //                auto lParam = (LPARAM)MAKELONG(dwKeys, 0x0F000 | media_cmd);
                //                if constexpr (debugmode) log("  Media key is forwarded out: wParam=%% lParam=%% cmd=%%", utf::to_hex(wParam), utf::to_hex(lParam), utf::to_hex(media_cmd));
                //                //::PostMessageW((HWND)master.hWnd, WM_APPCOMMAND, wParam, lParam);
                //                //::SendMessageW((HWND)master.hWnd, WM_APPCOMMAND, wParam, lParam);
                //                //gear.set_handled();
                //            }
                //        }
                //    }
                //};
                on(tier::mouserelease, input::key::MouseDragStart, [&](hids& gear)
                {
                    if (fsmode != winstate::normal) return;
                    moving = true;
                    mouse_send_halt();
                    auto dxdy = twod{ std::round(gear.delta.get() * cellsz) };
                    move_window(dxdy);
                    sync_pixel_layout(); // Align grips and shadow.
                });
                on(tier::mouserelease, input::key::LeftDoubleClick, [&](hids& /*gear*/)
                {
                         if (fsmode == winstate::maximized) set_state(winstate::normal);
                    else if (fsmode == winstate::normal)    set_state(winstate::maximized);
                });
                on(tier::mouserelease, input::key::MouseWheel, [&](hids& gear)
                {
                    zoom_by_wheel(gear.whlfp, faux);
                });
                LISTEN(tier::release, input::events::focus::set::any, seed, -, (treeid = datetime::uniqueid(), digest = ui64{}))
                {
                    auto deed = bell::protos();
                    auto state = deed == input::events::focus::set::on.id;
                    stream.sysfocus.send(stream.intio, seed.gear_id, state, seed.focus_type, treeid, ++digest);
                };
                LISTEN(tier::release, e2::form::prop::ui::title, head_foci)
                {
                    update_header(); // Update focus indicator.
                };
                LISTEN(tier::release, e2::form::prop::ui::header, utf8)
                {
                    if (utf8.length()) // Update os window title.
                    {
                        auto filtered = cell::to_utf8(ui::para{ utf8 }.content());
                        window_set_title(filtered);
                    }
                    auto window_id = id_t{};
                    stream.header.send(stream.intio, window_id, utf8);
                };
                LISTEN(tier::release, e2::form::prop::ui::footer, utf8)
                {
                    update_footer();
                    auto window_id = id_t{};
                    stream.footer.send(stream.intio, window_id, utf8);
                };

                normsz = master.effective_area;
                size_window(); // First resize.
                set_state(config.win_state, true/*don't window_sync_taskbar*/);
                sync_blinky_mask();
                sync_bits(faux);
                base::broadcast(tier::anycast, e2::form::upon::started, This()); // Subscribe on ui::title update with pro::focus.
                window_initialize(); // Trigger WM_SETFOCUS/event::FocusIn and ui::header update.
            }
            auto winio = std::thread{ [&]
            {
                auto sync = [&](view data)
                {
                    auto lock = bell::sync();
                    stream.sync(data);
                    update_gui();
                    //todo combine these two?
                    stream.request_jgc(stream.intio);
                    stream.request_images(stream.intio);
                };
                directvt::binary::stream::reading_loop(stream.intio, sync);
                stream.stop(); // Wake up waiting objects, if any.
                window_shutdown(); // Interrupt dispatching.
            }};
            window_message_pump();
            //for (auto& l : layers) layer_delete(l);
            stream.intio.shut(); // Close link to server. Interrupt binary reading loop.
            base::dequeue(); // Clear task queue.
            winio.join();
            bell::sensors.clear(); // Reset all subscriptions.
        }
    };
}

#if defined(_WIN32)

namespace netxs::gui
{
    struct window : winbase
    {
        struct tsfl : ITfContextOwnerCompositionSink, // To declare we are composition owner.
                      ITfContextOwner,
                      ITfTextEditSink, // To catch composition updates.
                      ITfEditSession
        {
            window&                        owner;
            ComPtr<ITfThreadMgrEx>         tsf_thread_manager;
            ComPtr<ITfDocumentMgr>         tsf_document_manager;
            ComPtr<ITfContext>             tsf_context;
            ComPtr<ITfSource>              tsf_source;
            ComPtr<ITfCategoryMgr>         tsf_category_manager;
            ComPtr<ITfDisplayAttributeMgr> tsf_attribute_manager;
            TfClientId                     tsf_registration_id = {};
            DWORD                          dwCookieContextOwner = TF_INVALID_COOKIE;
            DWORD                          dwCookieTextEditSink = TF_INVALID_COOKIE;

            tsfl(window& owner) // start() should be run under UI lock to be able to query input fields.
                : owner{ owner }
            { }
            #define log(...)

            // IUnknown
            ULONG refs = 1;
            STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj)
            {
                if (!ppvObj) return E_POINTER;
                *ppvObj = nullptr;
                log("call: QueryInterface ", os::guid(riid));
                     if (::IsEqualGUID(riid, IID_ITfContextOwner))                { *ppvObj = (ITfContextOwner*)this;                           log("    ask: IID_ITfContextOwner"); }
                else if (::IsEqualGUID(riid, IID_ITfTextEditSink))                { *ppvObj = (ITfTextEditSink*)this;                           log("    ask: IID_ITfTextEditSink"); }
                else if (::IsEqualGUID(riid, IID_ITfContextOwnerCompositionSink)) { *ppvObj = (ITfContextOwnerCompositionSink*)this;            log("    ask: IID_ITfContextOwnerCompositionSink"); }
                else if (::IsEqualGUID(riid, IID_IUnknown))                       { *ppvObj = (IUnknown*)(ITfContextOwnerCompositionSink*)this; log("    ask: IID_IUnknown"); }
                if (*ppvObj)
                {
                    AddRef();
                    return S_OK;
                }
                else return E_NOINTERFACE;
            }
            ULONG STDMETHODCALLTYPE AddRef()  { log("call: AddRef ", refs, " +1"); return InterlockedIncrement(&refs); }
            ULONG STDMETHODCALLTYPE Release() { log("call: DecRef ", refs, " -1"); auto r = InterlockedDecrement(&refs); if (r == 0) delete this; return r; }

            void fill_attr(cell& mark, TfGuidAtom atom)
            {
                if (atom == TF_INVALID_GUIDATOM) mark.und(unln::dashed);
                else
                {
                    auto guid = GUID{};
                    auto attr = TF_DISPLAYATTRIBUTE{};
                    auto info = ComPtr<ITfDisplayAttributeInfo>{};
                    if (SUCCEEDED(tsf_category_manager->GetGUID(atom, &guid))
                     && SUCCEEDED(tsf_attribute_manager->GetDisplayAttributeInfo(guid, info.GetAddressOf(), nullptr))
                     && SUCCEEDED(info->GetAttributeInfo(&attr)))
                    {
                        auto color = [](auto c){ return argb{ (ui32)(c.type == TF_CT_COLORREF ? c.cr : ::GetSysColor(c.nIndex)) }; };
                        if (attr.crText.type != TF_CT_NONE    ) mark.fgc(color(attr.crText));
                        if (attr.crBk.type   != TF_CT_NONE    ) mark.bgc(color(attr.crBk));
                        if (attr.crLine.type != TF_CT_NONE    ) mark.unc(color(attr.crLine));
                        if (attr.lsStyle     == TF_LS_SOLID   ) mark.und(unln::line);
                        if (attr.fBoldLine   == TRUE          ) mark.und(unln::biline);
                        if (attr.lsStyle     == TF_LS_DOT     ) mark.und(unln::dotted);
                        if (attr.lsStyle     == TF_LS_DASH    ) mark.und(unln::dashed);
                        if (attr.lsStyle     == TF_LS_SQUIGGLE) mark.und(unln::wavy);
                    }
                }
            }

            // ITfEditSession
            STDMETHODIMP DoEditSession(TfEditCookie ec)
            {
                log(" call: DoEditSession ec=", utf::to_hex(ec));
                auto composition = ComPtr<ITfRange>{};
                auto utf16 = wide{};
                auto width = LONG{};
                auto fixed = LONG{ LONG_MAX };
                auto caret = LONG{ LONG_MAX };
                auto count = ULONG{};
                auto attrs = std::vector<std::pair<si32, cell>>{};
                auto guids = std::to_array({ &GUID_PROP_ATTRIBUTE, &GUID_PROP_COMPOSING });
                auto piece = std::array<wchr, 64>{};
                auto props = ComPtr<ITfReadOnlyProperty>{};
                auto parts = ComPtr<IEnumTfRanges>{};
                if (SUCCEEDED(tsf_context->GetStart(ec, composition.GetAddressOf()))
                 && SUCCEEDED(composition->ShiftEnd(ec, LONG_MAX, &width, nullptr))
                 && SUCCEEDED(tsf_context->TrackProperties(guids.data(), (ULONG)guids.size(), nullptr, 0, props.GetAddressOf()))
                 && SUCCEEDED(props->EnumRanges(ec, parts.GetAddressOf(), composition.Get())))
                {
                    auto ranges = std::array<ITfRange*, 15>{};
                    while (parts->Next((ULONG)ranges.size(), ranges.data(), &count), count)
                    {
                        for (auto range : std::span{ ranges.data(), count })
                        {
                            auto marker = cell{};
                            auto buffer = VARIANT{};
                            auto length = utf16.size();
                            auto values = std::array<TF_PROPERTYVAL, guids.size()>{};
                            auto v_iter = ComPtr<IEnumTfPropertyValue>{};
                            ::VariantInit(&buffer);
                            if (SUCCEEDED(props->GetValue(ec, range, &buffer))
                             && SUCCEEDED(buffer.punkVal->QueryInterface(IID_IEnumTfPropertyValue, (void**)v_iter.GetAddressOf()))
                             && SUCCEEDED(v_iter->Next((ULONG)guids.size(), values.data(), nullptr)))
                            {
                                for (auto& v : values)
                                {
                                    auto is_si32 = V_VT(&v.varValue) == VT_I4;
                                    auto int_val = is_si32 ? V_I4(&v.varValue) : 0;
                                         if (::IsEqualGUID(v.guidId, GUID_PROP_ATTRIBUTE)) fill_attr(marker, int_val);
                                    else if (fixed == LONG_MAX && int_val && ::IsEqualGUID(v.guidId, GUID_PROP_COMPOSING)) fixed = (LONG)length;
                                    ::VariantClear(&v.varValue);
                                }
                            }
                            ::VariantClear(&buffer);
                            while (SUCCEEDED(range->GetText(ec, TF_TF_MOVESTART, piece.data(), (ULONG)piece.size(), &count)) && count)
                            {
                                utf16.append(piece.data(), count);
                                if (count != piece.size()) break;
                            }
                            if (fixed != LONG_MAX) // Store attributes only for unstable segments. Comment it to allow colored input.
                            {
                                auto delta = utf16.size() - length;
                                if (delta) attrs.emplace_back((si32)delta, marker);
                            }
                            range->Release();
                        }
                        count = 0;
                    }
                    auto selection = TF_SELECTION{};
                    if (SUCCEEDED(tsf_context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &count)) && count)
                    {
                        auto hcond = TF_HALTCOND{ .pHaltRange = selection.range, .aHaltPos = selection.style.ase == TF_AE_START ? TF_ANCHOR_START : TF_ANCHOR_END };
                        auto start = ComPtr<ITfRange>{};
                        if (SUCCEEDED(tsf_context->GetStart(ec, start.GetAddressOf()))) start->ShiftEnd(ec, LONG_MAX, &caret, &hcond);
                        if (selection.range) selection.range->Release();
                    }
                    if (fixed && utf16.size()) // Drop fixed segment from composition.
                    {
                        auto range = ComPtr<ITfRange>{};
                        auto ok = SUCCEEDED(tsf_context->GetStart(ec, range.GetAddressOf()))
                               && SUCCEEDED(range->ShiftEnd(ec, fixed, &width, nullptr))
                               && SUCCEEDED(range->SetText(ec, 0, nullptr, 0));
                        if (!ok)
                        {
                            log(ansi::err("range->SetText failed"));
                        }
                    }
                }
                auto whole = wiew{ utf16 };
                auto rigid = whole.substr(0, fixed);
                auto fluid = whole.substr(rigid.size());
                auto anons = ansi::escx{};
                caret = std::clamp(caret - (LONG)rigid.size(), LONG{}, (LONG)fluid.size());
                if (fluid.size())
                {
                    auto cache = fluid;
                    auto brush = cell{};
                    auto index = 0;
                    for (auto& [l, c] : attrs)
                    {
                        c.scan_attr(brush, anons);
                        if (caret >= index && caret < index + l)
                        {
                            auto s = caret - index;
                            utf::to_utf(cache.substr(0, s), anons);
                            anons.scp(); // Inline caret.
                            utf::to_utf(cache.substr(s, l - s), anons);
                        }
                        else utf::to_utf(cache.substr(0, l), anons);
                        cache.remove_prefix(l);
                        index += l;
                    }
                    if (caret == index) anons.scp(); // Inline caret.
                }
                auto yield = utf::to_utf(rigid);
                log(" whole=", ansi::hi(utf::to_utf(whole)), " fixed=", ansi::hi(yield),
                  "\n fluid=", ansi::hi(utf::to_utf(fluid)), " anons=", ansi::pushsgr().hi(anons).popsgr(), " attrs=", attrs.size(), " cursor=", caret);
                if (yield.size()) owner.keybd_send_input(yield, input::keybd::type::imeinput);
                owner.keybd_send_input(anons, input::keybd::type::imeanons);
                return S_OK;
            }

            // ITfContextOwnerCompositionSink
            STDMETHODIMP OnStartComposition(ITfCompositionView*, BOOL* pfOk) { if (pfOk) *pfOk = TRUE; return S_OK; }
            STDMETHODIMP OnUpdateComposition(ITfCompositionView*, ITfRange*) { return S_OK; }
            STDMETHODIMP OnEndComposition(ITfCompositionView*)               { return S_OK; }

            // ITfTextEditSink
            STDMETHODIMP OnEndEdit(ITfContext* /*pic*/, TfEditCookie /*ecReadOnly*/, ITfEditRecord* /*pEditRecord*/)
            {
                log("call: OnEndEdit");
                auto hrSession = HRESULT{};
                if (!SUCCEEDED(tsf_context->RequestEditSession(tsf_registration_id, this, TF_ES_READWRITE | TF_ES_ASYNC, &hrSession))) // Enqueue an implicit call to DoEditSession(ec).
                {
                    log(ansi::err("RequestEditSession failed"));
                }
                else if (!SUCCEEDED(hrSession))
                {
                    log(ansi::err("hrSession failed"));
                }
                return S_OK;
            }

            // ITfContextOwner
            STDMETHODIMP GetAttribute(REFGUID /*rguidAttribute*/, VARIANT* /*pvarValue*/) { return E_NOTIMPL; }
            STDMETHODIMP GetACPFromPoint(POINT const* /*ptScreen*/, DWORD /*dwFlags*/, LONG* /*pacp*/) { return E_NOTIMPL; }
            STDMETHODIMP GetWnd(HWND* phwnd)
            {
                *phwnd = (HWND)owner.master.hWnd;
                return S_OK;
            }
            STDMETHODIMP GetStatus(TF_STATUS* pdcs)
            {
                log("call: GetStatus -> ", pdcs);
                if (!pdcs) return E_POINTER;
                pdcs->dwDynamicFlags = TS_SD_UIINTEGRATIONENABLE; // To indicate owr support of IME UI integration.
                pdcs->dwStaticFlags = TS_SS_TRANSITORY; // It is expected to have a short usage cycle.
                return S_OK;
            }
            STDMETHODIMP GetScreenExt(RECT* prc) // Returns the bounding box, in screen coordinates, of the document display.
            {
                if (prc)
                {
                    auto r = owner.master.live ? owner.master.effective_area : rect{}; // Reply an empty rect if window is hidden.
                    //static auto random = true;
                    //if ((random = !random)) r.coor += dot_11; // Randomize coord to trigger IME to update their coords.
                    *prc = RECT{ r.coor.x, r.coor.y, r.coor.x + r.size.x, r.coor.y + r.size.y };
                    log("call: GetScreenExt -> ", r);
                }
                return S_OK;
            }
            STDMETHODIMP GetTextExt(LONG acpStart, LONG acpEnd, RECT* prc, BOOL* pfClipped) // Returns the bounding box, in screen coordinates, of the text at the specified character positions.
            {
                log("call: GetTextExt acpStart=", acpStart, " acpEnd=", acpEnd);
                if (pfClipped) *pfClipped = FALSE;
                if (prc)
                {
                    auto r = rect{};
                    if (owner.master.live) // Reply an empty rect if window is hidden.
                    {
                        //todo throttle by 400ms
                        owner.update_input_field_list(acpStart, acpEnd);
                        auto& field_list = owner.fields;
                        if (field_list.empty()) return GetScreenExt(prc);
                        else
                        {
                            auto head = field_list.begin();
                            auto tail = field_list.end();
                            while (head != tail && !head->trim(owner.master.effective_area)) ++head; // Drop all fields that outside client.
                            if (head != tail)
                            {
                                r = field_list.front();
                                log(" field: ", r);
                                while (head != tail)
                                {
                                    auto f = *head++;
                                    if (f.trim(owner.master.effective_area))
                                    {
                                        log(" field: ", f);
                                        r.unitewith(f);
                                    }
                                }
                            }
                        }
                    }
                    *prc = RECT{ r.coor.x, r.coor.y, r.coor.x + r.size.x, r.coor.y + r.size.y };
                }
                return S_OK;
            }

            void set_focus()
            {
                if (!tsf_thread_manager) start();
                if (tsf_thread_manager) tsf_thread_manager->SetFocus(tsf_document_manager.Get());
            }
            void start()
            {
                log("call: start");
                auto ec = TfEditCookie{};
                auto ok = SUCCEEDED(::CoInitialize(NULL)) // TSF supports STA only.
                       && SUCCEEDED(::CoCreateInstance(CLSID_TF_CategoryMgr,         NULL, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,         (void**)tsf_category_manager.GetAddressOf()))
                       && SUCCEEDED(::CoCreateInstance(CLSID_TF_DisplayAttributeMgr, NULL, CLSCTX_INPROC_SERVER, IID_ITfDisplayAttributeMgr, (void**)tsf_attribute_manager.GetAddressOf()))
                       && SUCCEEDED(::CoCreateInstance(CLSID_TF_ThreadMgr,           NULL, CLSCTX_INPROC_SERVER, IID_ITfThreadMgr,           (void**)tsf_thread_manager.GetAddressOf()))
                       && SUCCEEDED(tsf_thread_manager->Activate(&tsf_registration_id))
                       && SUCCEEDED(tsf_thread_manager->CreateDocumentMgr(tsf_document_manager.GetAddressOf()))
                       && SUCCEEDED(tsf_document_manager->CreateContext(tsf_registration_id, 0, (ITfContextOwnerCompositionSink*)this, tsf_context.GetAddressOf(), &ec))
                       && SUCCEEDED(tsf_context->QueryInterface(IID_ITfSource, (void**)tsf_source.GetAddressOf()))
                       && SUCCEEDED(tsf_source->AdviseSink(IID_ITfContextOwner, (ITfContextOwner*)this, &dwCookieContextOwner))
                       && SUCCEEDED(tsf_source->AdviseSink(IID_ITfTextEditSink, (ITfTextEditSink*)this, &dwCookieTextEditSink))
                       && SUCCEEDED(tsf_document_manager->Push(tsf_context.Get()));
                if (ok)
                {
                    log("TSF activated",
                               "\n    tsf_document_manager=", tsf_document_manager.Get(),
                               "\n    tsf_context=", tsf_context.Get(),
                               "\n    tsf_source=", tsf_source.Get(),
                               "\n    tsf_category_manager=", tsf_category_manager.Get(),
                               "\n    tsf_attribute_manager=", tsf_attribute_manager.Get(),
                               "\n    dwCookieTextEditSink=", dwCookieTextEditSink,
                               "\n    dwCookieContextOwner=", dwCookieContextOwner);
                }
                else
                {
                    log("TSF activation failed");
                }
            }
            void stop()
            {
                log("call: stop");
                if (dwCookieTextEditSink != TF_INVALID_COOKIE) tsf_source->UnadviseSink(dwCookieTextEditSink);
                if (dwCookieContextOwner != TF_INVALID_COOKIE) tsf_source->UnadviseSink(dwCookieContextOwner);
                if (tsf_document_manager)                      tsf_document_manager->Pop(TF_POPF_ALL);
                if (tsf_thread_manager)                        tsf_thread_manager->Deactivate();
                ::CoUninitialize();
            }
            #undef log
        };

        tsfl tslink{ *this }; // window: TSF link.
        MSG  winmsg{};        // window: Last OS window message.
        wide toWIDE{};        // window: UTF-16 conversion buffer.
        bool fake_ralt{};     // window: Fake alt/ctrl key events on AltGr press/release (non-US kb layouts).
        ui32 fake_time{};     // window: Fake alt/ctrl event time stamp.
        si32 fake_scan{};     // window: Fake LeftCtrl scancode.
        flag shutdown_called{}; // window: window_shutdow was called.
        std::array<byte, 256> vkstat{}; // window: Win32 keyboard virtual keys state.
        std::mutex       repost_mutex{}; // window: Repost mutex.
        std::deque<cont> repost_queue{}; // window: Reposted blobs which are sent via SendMessage.

        window(auto&& ...Args)
            : winbase{ Args... }
        {
            auto proc = (LONG(_stdcall*)(si32))::GetProcAddress(::GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessInternal");
            if (proc) proc(2/*PROCESS_PER_MONITOR_DPI_AWARE*/);
        }

        void clipboard_set(input::clipdata& clipdata)
        {
            os::clipboard::set(clipdata);
        }
        void layer_sync_bits(layer& s, rect area, bool zeroize = faux)
        {
            if (s.hdc && area)
            {
                s.allocated_area.coor = area.coor;
                if (s.allocated_area.size(area.size))
                {
                    auto ptr = (void*)nullptr;
                    auto bmi = BITMAPINFO{ .bmiHeader = { .biSize        = sizeof(BITMAPINFOHEADER),
                                                          .biWidth       = s.allocated_area.size.x,
                                                          .biHeight      = -s.allocated_area.size.y,
                                                          .biPlanes      = 1,
                                                          .biBitCount    = 32,
                                                          .biCompression = BI_RGB }};
                    if (auto hbm = ::CreateDIBSection((HDC)s.hdc, &bmi, DIB_RGB_COLORS, &ptr, 0, 0)) // 0.050 ms
                    {
                        ::DeleteObject(::SelectObject((HDC)s.hdc, hbm));
                        zeroize = faux;
                        s.data = bits{ std::span<argb>{ (argb*)ptr, (sz_t)s.allocated_area.size.x * s.allocated_area.size.y }, s.allocated_area };
                    }
                    else log("%%Compatible bitmap creation error: %ec%", prompt::gui, ::GetLastError());
                }
                else
                {
                    s.data.move(s.allocated_area.coor);
                }
                if (zeroize) s.wipe();
            }
        }
        void layer_delete(layer& s)
        {
            if (s.hdc)
            {
                ::DeleteDC((HDC)s.hdc);
                s.hdc = {};
            }
            for (auto eventid : s.klok) ::KillTimer((HWND)s.hWnd, eventid);
        }
        void layer_timer_start(layer& s, span elapse, ui32 eventid)
        {
            if (eventid)
            {
                if (std::find(s.klok.begin(), s.klok.end(), eventid) == s.klok.end()) s.klok.push_back(eventid);
                ::SetTimer((HWND)s.hWnd, eventid, datetime::round<ui32>(elapse), nullptr);
            }
        }
        void layer_timer_stop(layer& s, ui32 eventid)
        {
            auto iter = std::find(s.klok.begin(), s.klok.end(), eventid);
            if (iter != s.klok.end())
            {
                ::KillTimer((HWND)s.hWnd, eventid);
                s.klok.erase(iter);
            }
        }
        void layers_move()
        {
            auto window_coor = POINT{};
            auto update_info = UPDATELAYEREDWINDOWINFO{ .cbSize = sizeof(UPDATELAYEREDWINDOWINFO),
                                                        .pptDst = &window_coor };
            for (auto& l : layers)
            {
                auto& s = l.get();
                auto target_coor = s.live ? s.allocated_area.coor : s.hidden;
                if (s.presented_area.coor(target_coor))
                {
                    window_coor = { s.presented_area.coor.x, s.presented_area.coor.y };
                    ::UpdateLayeredWindowIndirect((HWND)s.hWnd, &update_info); // ::UpdateLayeredWindowIndirect doesn't send any window messages (::DeferWindowPos causes a deadlock if windproc is busy).
                }
            }
        }
        //todo static
        void keybd_reset_deadkey(arch hkl = {})
        {
            auto uc = L' ';
            auto ks = std::array<byte, 256>{};
            auto vk = input::key::map::data(input::key::Space).vkey;
            auto sc = input::key::map::data(input::key::Space).scan;
            ::ToUnicodeEx(vk, sc, ks.data(), &uc, 1, 0, (HKL)hkl);
        }
        void _keybd_peek_layout(si32 virtcod, si32 scancod, bool extflag, text& shifted, text& unshift, arch layout_id, bool apply_modifiers)
        {
            shifted.clear();
            unshift.clear();
            auto is_printable = scancod && ((virtcod <= 0x20)
                                         || (virtcod >= 0x30 && virtcod <= 0x5A)
                                         || (virtcod >= 0x60 && virtcod <= 0x6F)
                                         || (virtcod == 0x92) // Numpad equal.
                                         || (virtcod >= 0xB8 && virtcod <= 0xE6));
            auto hkl = layout_id ? (HKL)layout_id : ::GetKeyboardLayout(0);
            if (is_printable && virtcod != last_deadkey_vkey) // Alphanumeric + punctuation (excluding deadkeys).
            {
                if (extflag) scancod |= ENHANCED_KEY;
                auto buf = wide(8, 0);
                auto key_matrix = std::array<byte, 256>{};
                if (apply_modifiers)
                {
                    if (fake_ralt) // Emulate AltGr pressed.
                    {
                        key_matrix[vkey::ctrl ] = 0x80;
                        key_matrix[vkey::lctrl] = 0x80;
                        key_matrix[vkey::alt  ] = 0x80;
                        key_matrix[vkey::ralt ] = 0x80;
                    }
                    key_matrix[vkey::grselect] = vkstat[vkey::grselect]; // Respect GroupSelect (Level5Shift) on Canadian layout.
                    key_matrix[vkey::capslock] = vkstat[vkey::capslock];
                }
                auto rc = ::ToUnicodeEx(virtcod, scancod, key_matrix.data(), buf.data(), 8, 0, hkl);
                if (rc != 0)
                {
                    utf::to_utf(buf.data(), rc > 0 ? rc : 1, unshift);
                    if (rc < 0) keybd_reset_deadkey((arch)hkl);
                    key_matrix[vkey::shift ] = 0x80;
                    key_matrix[vkey::lshift] = 0x80;
                    rc = ::ToUnicodeEx(virtcod, scancod, key_matrix.data(), buf.data(), 8, 0, hkl);
                    if (rc != 0)
                    {
                        utf::to_utf(buf.data(), rc > 0 ? rc : 1, shifted);
                        if (rc < 0) keybd_reset_deadkey((arch)hkl);
                    }
                }
            }
        }
        void layer_present(layer& s)
        {
            if (!s.hdc)
            {
                s.sync.clear();
                return;
            }
            auto windowmoved = s.presented_area.coor(s.live ? s.allocated_area.coor : s.hidden);
            auto window_coor = POINT{ s.presented_area.coor.x, s.presented_area.coor.y };
            if (s.sync.empty())
            {
                if (windowmoved) // Hide window. Windows Server Core doesn't hide windows by ShowWindow(). Details: https://devblogs.microsoft.com/oldnewthing/20041028-00/?p=37453.
                {
                    auto update_info = UPDATELAYEREDWINDOWINFO{ .cbSize = sizeof(UPDATELAYEREDWINDOWINFO),
                                                                .pptDst = &window_coor };
                    ::UpdateLayeredWindowIndirect((HWND)s.hWnd, &update_info); // ::UpdateLayeredWindowIndirect doesn't send any window messages (::SetWindowPos causes a deadlock if windproc is busy).
                }
                return;
            }
            s.presented_area.size = s.allocated_area.size;
            auto blend_props = BLENDFUNCTION{ .BlendOp = AC_SRC_OVER, .SourceConstantAlpha = 255, .AlphaFormat = AC_SRC_ALPHA };
            auto bitmap_coor = POINT{};
            auto bitmap_size = SIZE{ s.presented_area.size.x, s.presented_area.size.y };
            auto update_area = RECT{};
            auto update_info = UPDATELAYEREDWINDOWINFO{ .cbSize   = sizeof(UPDATELAYEREDWINDOWINFO),
                                                        .pptDst   = windowmoved ? &window_coor : nullptr,
                                                        .psize    = &bitmap_size,
                                                        .hdcSrc   = (HDC)s.hdc,
                                                        .pptSrc   = &bitmap_coor,
                                                        .pblend   = &blend_props,
                                                        .dwFlags  = ULW_ALPHA,
                                                        .prcDirty = &update_area };
            //log("hWnd=", hWnd);
            auto update_proc = [&]
            {
                //log("\t", rect{{ update_area.left, update_area.top }, { update_area.right - update_area. left, update_area.bottom - update_area.top }});
                auto ok = ::UpdateLayeredWindowIndirect((HWND)s.hWnd, &update_info);
                if constexpr (debugmode) if (!ok)
                {
                    log("%%UpdateLayeredWindowIndirect call failed (%%)", prompt::gui, ::GetLastError());
                }
            };
            //static auto clr = 0; clr++;
            for (auto r : s.sync)
            {
                // Hilight changes
                //auto c = s.data;
                //netxs::misc::cage(c, r, dent{ dot_11 }, cell::shaders::blend(argb{ (tint)((clr - 1) % 8 + 1) }));
                r.coor -= s.allocated_area.coor;
                update_area = { r.coor.x, r.coor.y, r.coor.x + r.size.x, r.coor.y + r.size.y };
                update_proc();
                update_info.pptDst = {};
            }
            if (update_info.pptDst) // Just move window.
            {
                update_area = {};
                update_proc();
            }
            s.sync.clear();
        }
        void layers_present()
        {
            for (auto& l : layers)
            {
                layer_present(l);
            }
        }
        void window_set_title(view utf8)
        {
            base::enqueue<faux>([&, title = utf::to_utf(utf8)](auto& /*boss*/) // enqueue<faux> to avoid a deadlock when ::SetWindowTextW() calls ::SendMessage().
            {
                ::SetWindowTextW((HWND)master.hWnd, title.data());
            });
        }
        view keybd_view_vkstat()
        {
            auto vkstat_shadow = view{ (char*)vkstat.data(), vkstat.size() * sizeof(vkstat[0]) };
            return vkstat_shadow;
        }
        bool keybd_test_pressed(si32 virtcod, si32 keycode = 0)
        {
            if (keycode == input::key::AltGr) return fake_ralt;
            else if (fake_ralt)
            {
                     if (virtcod == vkey::lctrl) return faux;
                else if (virtcod == vkey::ralt ) return faux;
                else if (virtcod == vkey::ctrl ) return !!(vkstat[vkey::rctrl] & 0x80);
                else if (virtcod == vkey::alt  ) return !!(vkstat[vkey::lalt ] & 0x80);
            }
            return !!(vkstat[virtcod] & 0x80);
        }
        bool keybd_test_pressed_ex(si32 ext_virtcod, si32 keycode = 0)
        {
            return keybd_test_pressed(ext_virtcod & 0xFF, keycode); // Fliter extflag on win32.
        }
        bool keybd_read_pressed(si32 virtcod, si32 /*key_all*/ = 0)
        {
            if (fake_ralt) //todo get altgr state from stream::gear.pressed(input::key::AltGr) for unfocused window state
            {
                     if (virtcod == vkey::lctrl) return faux;
                else if (virtcod == vkey::ralt ) return faux;
            }
            return !!(::GetAsyncKeyState(virtcod) & 0x8000);
        }
        bool keybd_test_toggled(si32 virtcod) { return !!(vkstat[virtcod] & 0x01); }
        bool keybd_read_toggled(si32 virtcod) { return !!(::GetAsyncKeyState(virtcod) & 0x0001); }
        void _keybd_send_state(si32 virtcod = {},
                               si32 keystat = {},
                               si32 scancod = {},
                               bool extflag = {},
                               view cluster = {},
                               bool synth = faux,
                               byte payload = input::keybd::type::keypress)
        {
            auto state = synth ? keymod
                               : keybd_test_state();
            auto changed = std::exchange(keymod, state) != keymod || synth;
            keybd_test_ctrl();
            auto& gear = *stream.gears;
            if ((changed || gear.ctlstat != keymod))
            {
                gear.ctlstat = keymod;
                if (stream.m.enabled == hids::stat::ok)
                {
                    stream.m.ctlstat = keymod;
                    stream.m.timecod = datetime::now();
                    stream.m.changed++;
                    stream.mouse(stream.m); // Fire mouse event to update kb modifiers.
                }
            }
            gear.payload = payload;
            gear.extflag = extflag;
            gear.virtcod = virtcod;
            gear.scancod = scancod;
            _keybd_peek_layout(virtcod, scancod, extflag, gear.shifted, gear.unshift, 0, true);
            auto keycode = input::key::xlat_direct(virtcod, scancod, extflag, layout_hint, [&]
            {
                auto latin_shifted = text{};
                auto latin_unshift = text{};
                _keybd_peek_layout(virtcod, scancod, extflag, latin_shifted, latin_unshift, hkl_latin, faux);
                return std::pair{ latin_shifted, latin_unshift };
            });
            if ((gear.keystat == input::key::released || keycode != gear.keycode) && keystat == input::key::repeated) keystat = input::key::pressed; // LeftMod+RightMod press is treated by the Windows OS as a repeated LeftMod.
            gear.keystat = keystat;
            gear.keycode = keycode;
            gear.xlayout = xlayout;
            gear.cluster = cluster;
            if constexpr (debugmode) log("shifted='%%' unshift='%%'", utf::debase<faux, faux>(gear.shifted), utf::debase<faux, faux>(gear.unshift));
            auto repeat_ctrl = keystat == input::key::repeated && (virtcod == vkey::shift    || virtcod == vkey::ctrl    || virtcod == vkey::alt
                                                                || virtcod == vkey::capslock || virtcod == vkey::numlock || virtcod == vkey::scrllock
                                                                || virtcod == vkey::lsuper   || virtcod == vkey::rsuper  || virtcod == vkey::altgr);
            //keybd_print_vkstat("keybd_send_state");
            if constexpr (debug_foci) log(ansi::clr(cyanlt, utf::fprint("  _keybd_send_state()")));
            if (changed || (!repeat_ctrl && (scancod != 0 || !cluster.empty()))) // We don't send repeated modifiers.
            {
                if constexpr (debug_foci) log(ansi::clr(cyanlt, utf::fprint("   stream_keybd")));
                synth ? chords.build(gear)
                      : chords.build(gear, [&](auto ext_vk, auto keyid){ return !keybd_test_pressed_ex(ext_vk, keyid); });
                stream_keybd(gear);
            }
        }
        void keybd_sync_shift(bool async)
        {
            //Left/RightShift detection notes: The event of releasing any Shift key while both Shift keys are pressed
            //                                 may be completely lost on Windows (LeftShift on physical host or RightShift in RDP sesssion).
            auto old_ls = keymod & mods::LShift;
            auto old_rs = keymod & mods::RShift;
            auto new_ls = async ? keybd_test_pressed(vkey::lshift) : keybd_read_pressed(vkey::lshift);
            auto new_rs = async ? keybd_test_pressed(vkey::rshift) : keybd_test_pressed(vkey::rshift);
            auto changed = new_ls != !!old_ls || new_rs != !!old_rs;
            //log("old_ls=%% old_rs=%%  new_ls=%% new_rs=%% keymod=%% async=%%", (si32)old_ls, (si32)old_rs, (si32)new_ls, (si32)new_rs, utf::to_hex(keymod), async);
            if (changed) // MS Windows Shift+Shift bug workaround.
            {
                auto& rshift = input::key::map::data(input::key::RightShift);
                auto& lshift = input::key::map::data(input::key::LeftShift);
                if (!new_ls && !new_rs && old_ls && old_rs && chords.pushed[input::key::LeftShift].stamp < chords.pushed[input::key::RightShift].stamp) // Respect release order.
                {
                    //if (old_rs && !new_rs) // RightShift released.
                    {
                        keymod &= ~mods::RShift;
                        _keybd_send_state(vkey::shift, input::key::released, rshift.scan, rshift.extflag, {}, true);
                    }
                    //if (old_ls && !new_ls) // LeftShift released.
                    {
                        keymod &= ~mods::LShift;
                        _keybd_send_state(vkey::shift, input::key::released, lshift.scan, lshift.extflag, {}, true);
                    }
                }
                else
                {
                    if (old_ls && !new_ls) // LeftShift released.
                    {
                        keymod &= ~mods::LShift;
                        _keybd_send_state(vkey::shift, input::key::released, lshift.scan, lshift.extflag, {}, true);
                    }
                    if (old_rs && !new_rs) // RightShift released.
                    {
                        keymod &= ~mods::RShift;
                        _keybd_send_state(vkey::shift, input::key::released, rshift.scan, rshift.extflag, {}, true);
                    }
                }
                if (!old_ls && new_ls) // LeftShift pressed.
                {
                    keymod |= mods::LShift;
                    _keybd_send_state(vkey::shift, input::key::pressed, lshift.scan, lshift.extflag, {}, true);
                }
                if (!old_rs && new_rs) // RightShift pressed.
                {
                    keymod |= mods::RShift;
                    _keybd_send_state(vkey::shift, input::key::pressed, rshift.scan, rshift.extflag, {}, true);
                }
                if (new_ls && new_rs) // Two Shifts pressed.
                {
                    layer_timer_start(master, 33ms, timers::shiftkeys); // Try to catch AnyShift release.
                }
            }
        }
        bool _keybd_read_input()
        {
            union key_state_t
            {
                ui32 token;
                struct
                {
                    ui32 repeat   : 16;// 0-15
                    ui32 scancode : 8; // 16-23
                    ui32 extended : 1; // 24
                    ui32 reserved : 4; // 25-28 (reserved)
                    ui32 context  : 1; // 29 (29 - context)
                    ui32 state    : 2; // 30-31: 0 - pressed, 1 - repeated, 2 - unknown, 3 - released
                } v;
            };
            auto param = key_state_t{ .token = (ui32)winmsg.lParam };
            if (param.v.state == 2/*unknown*/)
            {
                if constexpr (debugmode) log(ansi::clr(greenlt, "_keybd_read_input: param.v.state == 2/*unknown*/"));
                param.v.state = 3; // After multiple refocusing, 2 arrives instead of 3.
            }
            auto virtcod = std::clamp((si32)winmsg.wParam, 0, 255);
            // If the RightMod key is pressed simultaneously with the LeftMod key, the operating system will mistakenly report this as a repeat.
            auto keystat = param.v.state == 0 ? input::key::pressed
                         : param.v.state == 1 ? input::key::repeated
                         /*param.v.state ==3*/: input::key::released;
            auto extflag = !!param.v.extended;
            auto scancod = (si32)param.v.scancode;
            auto keytype = 0;
            if constexpr (debugmode) log("Vkey=%% extflag=%% scancod=%% keystat=%% winmsg.message=%%", utf::to_hex(virtcod), extflag, utf::to_hex(scancod), keystat, winmsg.message);
            //todo process Alt+Numpads on our side: use TSF message pump.
            //if (auto rc = os::nt::TranslateMessageEx(&winmsg, 1/*It doesn't work as expected: Do not process Alt+Numpad*/)) // ::TranslateMessageEx() do not update IME.
            ::TranslateMessage(&winmsg); // Update kb buffer + update IME. Alt_Numpads are sent via WM_IME_CHAR for IME-aware kb layouts. ! All WM_IME_CHARs are sent before any WM_KEYUP.
                                      // ::ToUnicodeEx() doesn't update IME.
            auto m = MSG{};           // ::TranslateMessage(&winmsg) sequentially decodes a stream of VT_PACKET messages into a sequence of WM_CHAR messages. Return always non-zero for WM_*KEY*.
            auto msgtype = winmsg.message == WM_KEYUP || winmsg.message == WM_KEYDOWN ? WM_CHAR : WM_SYSCHAR;
            while (::PeekMessageW(&m, {}, msgtype, msgtype, PM_REMOVE)) toWIDE.push_back((wchr)m.wParam);
            if (toWIDE.size()) keytype = 1;
            else
            {
                while (::PeekMessageW(&m, {}, msgtype + 1/*Peek WM_DEADCHAR*/, msgtype + 1, PM_REMOVE)) toWIDE.push_back((wchr)m.wParam);
                if (toWIDE.size()) keytype = 2;
            }
            ::GetKeyboardState(vkstat.data()); // Sync with thread kb state.
            //log("\tvkey=", utf::to_hex(virtcod), " pressed=", keystat, " scancod=", scancod);
            if constexpr (debugmode) log(" toWIDE.size=%% toWIDE=%% key_type=%%", toWIDE.size(), ansi::hi(utf::debase<faux, faux>(utf::to_utf(toWIDE))), keytype);

            keybd_sync_shift(faux); // Shift must be checked on any key event.
            if (virtcod == vkey::shift)
            {
                fake_time = {};
                return faux; // Handled by keybd_sync_shift(faux).
            }
            else if (virtcod == vkey::ctrl) // Detect if the pressed LeftCtrl is fake or not.
            {
                //AltGr detection notes: When AltGr is pressed, Windows maps it to Ctrl+Alt but injects them sequentially.
                //                       There's no guarantee that pressing AltGr will simultaneously trigger LCtrl+Ralt.
                //                       Under heavy thread/CPU load, PeekMessage/GetAsyncKeyState can miss the pending Alt on the immediate next cycle.
                //                       The right alt key is not present in the queue at exactly the same time as GetAsyncKeyState(VK_RMENU) does not see it.
                if (fake_ralt && !extflag) // Drop any LeftCtrl activity if AltGr pressed.
                {
                    fake_time = {};
                    return faux;
                }
                else if (!extflag && keystat == input::key::pressed) // Some LeftCtrl pressed.
                {
                    if constexpr (debugmode) log("left ctrl scancod=%% reserved=%% context=%% winmsg.lParam=%%", scancod, (ui32)(param.v.reserved), (ui32)param.v.context, winmsg.lParam);
                    std::this_thread::yield();
                    //std::this_thread::sleep_for(2ms);
                    if (::PeekMessageW(&m, {}, WM_KEYDOWN, WM_KEYDOWN, PM_NOREMOVE) && m.wParam == vkey::alt && m.lParam & (1 << 24)) // RightAlt with VK_MENU+extflag.
                    {
                        fake_ralt = true;
                        if constexpr (debugmode) log(ansi::hi("AltGr detected"));
                        return faux; // Don't send the fake LeftCtrl event.
                    }
                    else // Allow to send this LeftCtrl and keep waiting for the fake RightAlt with the same timestamp.
                    {
                        if constexpr (debugmode) log(ansi::err("No AltGr in the queue"));
                        fake_time = m.time;
                        fake_scan = scancod;
                    }
                }
                else
                {
                    if (keystat == input::key::released && chords.pressed(input::key::Break)) // Ctrl released before Pause. Forcing simulation of Break KeyUp.
                    {
                        auto& break_key = input::key::map::data(input::key::Break);
                        _keybd_send_state(vkey::cancel, input::key::released, break_key.scan, break_key.extflag, {}, true);
                        if constexpr (debugmode) log("Fake Pause 'release' key event generated");
                    }
                    fake_time = {};
                }
            }
            else
            {
                if (virtcod == vkey::alt) // Detect if the AltGr is active (pressed/repeated/released).
                {
                    if (extflag) // RightAlt.
                    {
                        if (!fake_ralt && fake_time && fake_time == m.time) // Fake Alt is arrived. So we must send a fake LeftCtrl release to compensate for sending a fake press.
                        {
                            fake_ralt = true;
                            keymod &= ~mods::LCtrl; // Pop left ctrl from the ctrlstate.
                            _keybd_send_state(vkey::ctrl, input::key::released, fake_scan, faux, {}, true);
                        }
                        if (fake_ralt) // Simulate AltGr.
                        {
                            input::vkey::set_altgr(virtcod, extflag);
                            if (keystat == input::key::released) // Clear the AltGr state if released.
                            {
                                fake_ralt = faux;
                            }
                        }
                    }
                }
                else if (virtcod == vkey::prntscrn) // Simulates a PrintScreen/SysReq key press if the os suppresses it.
                {
                    if (keystat == input::key::released)
                    {
                        auto& prntscrn_key = input::key::map::data(input::key::PrintScreen);
                        auto& sysreq_key = input::key::map::data(input::key::SysReq);
                        if (extflag == prntscrn_key.extflag && !chords.pressed(input::key::PrintScreen))
                        {
                            _keybd_send_state(virtcod, input::key::pressed, prntscrn_key.scan, prntscrn_key.extflag, {}, true);
                            if constexpr (debugmode) log("Fake PrintScreen 'pressed' key event generated");
                        }
                        else if (extflag == sysreq_key.extflag && !chords.pressed(input::key::SysReq))
                        {
                            _keybd_send_state(virtcod, input::key::pressed, sysreq_key.scan, sysreq_key.extflag, {}, true);
                            if constexpr (debugmode) log("Fake SysReq 'pressed' key event generated");
                        }
                    }
                }
                else if (virtcod == vkey::packet)
                {
                    if (toWIDE.size())
                    {
                        auto c = toWIDE.back();
                        if (c >= 0xd800 && c <= 0xdbff)
                        {
                            fake_time = {};
                            return faux; // Incomplete surrogate pair in VT_PACKET stream.
                        }
                    }
                }
                fake_time = {};
            }

            auto is_deadkey_released = last_deadkey_vkey && (keystat == input::key::released) && (virtcod == last_deadkey_vkey);
            auto cluster = utf::to_utf(toWIDE);
            toWIDE.clear();
            if (is_deadkey_released)
            {
                //if constexpr (debugmode) log("deadkey released");
                _keybd_send_state(virtcod, keystat, scancod, extflag, cluster, faux, input::keybd::type::deadkey);
                last_deadkey_vkey = {};
            }
            else if (keytype != 2)
            {
                if (keytype == 1)
                {
                    if (keystat == input::key::released) // Only Alt+Numpad fires on release.
                    {
                        _keybd_send_state(virtcod, keystat, scancod, extflag); // Release Alt. Send empty string.
                        keybd_send_input(cluster, input::keybd::type::imeinput); // Send Alt+Numpads result.
                        //keybd_print_vkstat("Alt+Numpad");
                        return true;
                    }
                }
                else
                {
                    cluster.clear();
                }
                _keybd_send_state(virtcod, keystat, scancod, extflag, cluster);
            }
            else
            {
                last_deadkey_vkey = virtcod;
                //if constexpr (debugmode) log("deadkey pressed");
                _keybd_send_state(virtcod, keystat, scancod, extflag, cluster, faux, input::keybd::type::deadkey);
            }
            //keybd_print_vkstat("keybd_read_input");
            return true;
        }
        si32 keybd_test_state()
        {
            auto state = 0;
            if (keybd_test_toggled(vkey::numlock )) state |= mods::NumLock;
            if (keybd_test_toggled(vkey::capslock)) state |= mods::CapsLock;
            if (keybd_test_toggled(vkey::scrllock)) state |= mods::ScrollLock;
            if (keybd_test_pressed(vkey::lshift  )) state |= mods::LShift;
            if (keybd_test_pressed(vkey::rshift  )) state |= mods::RShift;
            if (keybd_test_pressed(vkey::lctrl   )) state |= mods::LCtrl;
            if (keybd_test_pressed(vkey::rctrl   )) state |= mods::RCtrl;
            if (keybd_test_pressed(vkey::lalt    )) state |= mods::LAlt;
            if (keybd_test_pressed(vkey::ralt    )) state |= mods::RAlt; // We never equate AltGr with RAlt.
            if (keybd_test_pressed(vkey::lsuper  )) state |= mods::LSuper;
            if (keybd_test_pressed(vkey::rsuper  )) state |= mods::RSuper;
            return state;
        }
        si32 keybd_read_state()
        {
            auto state = 0;
            if (keybd_read_toggled(vkey::numlock )) state |= mods::NumLock;
            if (keybd_read_toggled(vkey::capslock)) state |= mods::CapsLock;
            if (keybd_read_toggled(vkey::scrllock)) state |= mods::ScrollLock;
            if (keybd_read_pressed(vkey::lshift  )) state |= mods::LShift;
            if (keybd_read_pressed(vkey::rshift  )) state |= mods::RShift;
            if (keybd_read_pressed(vkey::lctrl   )) state |= mods::LCtrl;
            if (keybd_read_pressed(vkey::rctrl   )) state |= mods::RCtrl;
            if (keybd_read_pressed(vkey::lalt    )) state |= mods::LAlt;
            if (keybd_read_pressed(vkey::ralt    )) state |= mods::RAlt; // We never equate AltGr with RAlt.
            if (keybd_read_pressed(vkey::lsuper  )) state |= mods::LSuper;
            if (keybd_read_pressed(vkey::rsuper  )) state |= mods::RSuper;
            return state;
        }
        void keybd_load_vkstat(view new_vkstat)
        {
            if (new_vkstat.size() == sizeof(vkstat))
            {
                std::memcpy(vkstat.data(), new_vkstat.data(), sizeof(vkstat));
            }
        }
        void keybd_print_vkstat(text s)
        {
            s += "\n    x0 x1 x2 x3 x4 x5 x6 x7 x8 x9 xA xB xC xD xE xF"s;
            auto i = 0;
            for (auto k : vkstat)
            {
                if (i % 16 == 0)
                {
                    s += "\n ";
                    utf::to_hex<true>(i, s, 2);
                    s += ' ';
                }
                     if (k == 0x80) s += ansi::fgc(tint::greenlt);
                else if (k == 0x01) s += ansi::fgc(tint::yellowlt);
                else if (k == 0x81) s += ansi::fgc(tint::cyanlt);
                else if (k)         s += ansi::fgc(tint::magentalt);
                else                s += ansi::nil();
                s += utf::to_hex(k) + ' ';
                i++;
            }
            log(s);
        }
        void window_message_pump()
        {
            while (::GetMessageW(&winmsg, 0, 0, 0) > 0)
            {
                //log("winmsg=", utf::to_hex(winmsg.message), " coor=", twod{ winmsg.pt.x, winmsg.pt.y }, " wP=", utf::to_hex(winmsg.wParam), " lP=", utf::to_hex(winmsg.lParam), " hwnd=", utf::to_hex(winmsg.hwnd));
                //if (winmsg.message == 0xC060) keybd_sync_state(); // Unstick the Win key when switching to the same keyboard layout using Win+Space.
                if (winmsg.message == WM_KEYDOWN    || winmsg.message == WM_KEYUP ||
                    winmsg.message == WM_SYSKEYDOWN || winmsg.message == WM_SYSKEYUP)
                {
                    _keybd_read_input();
                    sys_command(syscmd::update);
                }
                else
                {
                    if (keybd_test_pressed(vkey::rsuper) || keybd_test_pressed(vkey::lsuper)) keybd_sync_state(); // Hack: Unstick the Win key when switching to the same keyboard layout using Win+Space.
                    ::DispatchMessageW(&winmsg);
                }
            }
            tslink.stop();
        }
        void keybd_sync_state(si32 virtcod = {})
        {
            ::GetKeyboardState(vkstat.data());
            _keybd_send_state(virtcod);
            //keybd_print_vkstat("keybd_sync_state");
        }
        void keybd_read_vkstat() // Loading without sending. Will be sent after the focus bus is turned on.
        {
            ::GetKeyboardState(vkstat.data());
            vkstat[vkey::ctrl ] = (keybd_read_pressed(vkey::ctrl ) << 7); // Hack for focus_event(): Sometimes the keys become desynchronized for an unknown reason.
            vkstat[vkey::lctrl] = (keybd_read_pressed(vkey::lctrl) << 7); //
            vkstat[vkey::rctrl] = (keybd_read_pressed(vkey::rctrl) << 7); //
            //keybd_print_vkstat("keybd_read_vkstat");
            tslink.set_focus();
        }
        void keybd_wipe_vkstat()
        {
            auto n = vkstat[vkey::numlock ];
            auto c = vkstat[vkey::capslock];
            auto s = vkstat[vkey::scrllock];
            auto k = vkstat[vkey::kana    ];
            auto r = vkstat[vkey::oem_roya];
            auto l = vkstat[vkey::oem_loya];
            vkstat = {}; // Keep keybd locks only.
            vkstat[vkey::numlock ] = n;
            vkstat[vkey::capslock] = c;
            vkstat[vkey::scrllock] = s;
            vkstat[vkey::kana    ] = k;
            vkstat[vkey::oem_roya] = r;
            vkstat[vkey::oem_loya] = l;
            ::SetKeyboardState(vkstat.data()); // Sync thread kb state.
            //keybd_print_vkstat("deactivate");
        }
        auto is_layout_latin_based(HKL hkl)
        {
            static constexpr auto all_26_letters = (1 << ('z' - 'a' + 1)) - 1;
            auto c = wchr{};
            auto latin_mask = 0; // A-Z (26 bits).
            auto key_states = std::array<byte, 256>{};
            for (auto ex_bit : { 0x0000, 0xE000 })
            for (auto i = 1u; i < 0x100u; i++)
            {
                auto sc = i | ex_bit;
                if (auto vk = ::MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK, hkl))
                {
                    sc = ex_bit ? (i | ENHANCED_KEY) : i;
                    auto l = ::ToUnicodeEx(vk, sc, key_states.data(), &c, 1, 0, hkl);
                    if (l == 1 && (c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z'))
                    {
                        latin_mask |= (1 << ((c & 0x1F) - 1));
                        if (latin_mask == all_26_letters) return true;
                    }
                    else if (l < 0) // Reset deadkey.
                    {
                        key_states[vk] = 0x80; // Double press resets deadkey key.
                        ::ToUnicodeEx(vk, sc, key_states.data(), &c, 1, 0, hkl);
                        key_states[vk] = 0x00;
                    }
                }
            }
            return faux;
        }
        auto _keybd_find_latin_layout() // Find any installed latin-based keyboard layout.
        {
            auto latin_hkl = HKL{};
            auto layout_count = ::GetKeyboardLayoutList(0, nullptr);
            auto layouts = std::vector<HKL>(layout_count);
            ::GetKeyboardLayoutList(layout_count, layouts.data());
            if constexpr (debugmode)
            {
                log("Installed layouts:");
                for (auto hkl : layouts) log("  %%", hkl);
            }
            for (auto hkl : layouts) // Iterate over user's layouts.
            {
                if (is_layout_latin_based(hkl))
                {
                    latin_hkl = hkl;
                    break;
                }
            }
            if constexpr (debugmode)
            if (!latin_hkl)
            {
                log("Latin-based keyboard layout not found");
            }
            return (arch)latin_hkl;
        }
        void keybd_turn_layout(ui32 hkl32)
        {
            auto hkl = (HKL)(arch)(si32)hkl32; // Restore negative bits if it is.
            if constexpr (debugmode) log("The keyboard layout was forced to switch to hkl=%%", utf::to_hex(hkl));
            ::ActivateKeyboardLayout(hkl, 0);
            keybd_sync_layout();
        }
        void keybd_sync_layout()
        {
            keybd_sync_state();
            auto hkl = ::GetKeyboardLayout(0); // Get current layout's hkl.
            auto layout_id = (ui32)(arch)hkl;
            if (is_layout_latin_based(hkl))
            {
                hkl_latin = (arch)hkl;
            }
            else
            {
                if constexpr (debugmode) log("The %% layout is not latin-based. Looking for a fallback layout.", utf::adjust(utf::to_hex(layout_id), 8, "0", true));
                hkl_latin = _keybd_find_latin_layout(); // Find hkl fallback.
            }
            if (std::exchange(xlayout, layout_id) != layout_id)
            {
                log("%%Keyboard layout changed to ", prompt::gui, utf::adjust(utf::to_hex(layout_id), 8, "0", true));
                winbase::keybd_sync_layout();
            }
        }
        static constexpr auto mediakey_map = []
        {
            auto key_list = std::to_array<std::pair<si32, si32>>(
            {
                { APPCOMMAND_BROWSER_BACKWARD                 , input::key::BrowserBackward     }, // 1 Navigate backward.
                { APPCOMMAND_BROWSER_FORWARD                  , input::key::BrowserForward      }, // 2 Navigate forward.
                { APPCOMMAND_BROWSER_REFRESH                  , input::key::BrowserRefresh      }, // 3 Refresh page.
                { APPCOMMAND_BROWSER_STOP                     , input::key::BrowserStop         }, // 4 Stop download.
                { APPCOMMAND_BROWSER_SEARCH                   , input::key::BrowserSearch       }, // 5 Open search.
                { APPCOMMAND_BROWSER_FAVORITES                , input::key::BrowserFavorites    }, // 6 Open favorites.
                { APPCOMMAND_BROWSER_HOME                     , input::key::BrowserHome         }, // 7 Navigate home.
                { APPCOMMAND_VOLUME_MUTE                      , input::key::MediaVolMute        }, // 8 Mute the volume.
                { APPCOMMAND_VOLUME_DOWN                      , input::key::MediaVolDown        }, // 9 Lower the volume.
                { APPCOMMAND_VOLUME_UP                        , input::key::MediaVolUp          }, // 10 Raise the volume.
                { APPCOMMAND_MEDIA_NEXTTRACK                  , input::key::MediaNext           }, // 11 Go to next track.
                { APPCOMMAND_MEDIA_PREVIOUSTRACK              , input::key::MediaPrev           }, // 12 Go to previous track.
                { APPCOMMAND_MEDIA_STOP                       , input::key::MediaStop           }, // 13 Stop playback.
                { APPCOMMAND_MEDIA_PLAY_PAUSE                 , input::key::MediaPlayPause      }, // 14 Play or pause playback. If there are discrete Play and Pause buttons, applications should take action on this command as well as APPCOMMAND_MEDIA_PLAY and APPCOMMAND_MEDIA_PAUSE.
                { APPCOMMAND_LAUNCH_MAIL                      , input::key::Mail                }, // 15 Open mail.
                { APPCOMMAND_LAUNCH_MEDIA_SELECT              , input::key::MediaSelectMode     }, // 16 Go to Media Select mode.
                { APPCOMMAND_LAUNCH_APP1                      , input::key::AppStart1           }, // 17 Start App1.
                { APPCOMMAND_LAUNCH_APP2                      , input::key::AppStart2           }, // 18 Start App2.
                { APPCOMMAND_BASS_DOWN                        , input::key::MediaBassDown       }, // 19 Decrease the bass.
                { APPCOMMAND_BASS_BOOST                       , input::key::MediaBassBoost      }, // 20 Toggle the bass boost on and off.
                { APPCOMMAND_BASS_UP                          , input::key::MediaBassUp         }, // 21 Increase the bass.
                { APPCOMMAND_TREBLE_DOWN                      , input::key::MediaTrebleDown     }, // 22 Decrease the treble.
                { APPCOMMAND_TREBLE_UP                        , input::key::MediaTrebleUp       }, // 23 Increase the treble.
                { APPCOMMAND_MICROPHONE_VOLUME_MUTE           , input::key::MicMute             }, // 24 Mute the microphone.
                { APPCOMMAND_MICROPHONE_VOLUME_DOWN           , input::key::MicVolDown          }, // 25 Decrease microphone volume.
                { APPCOMMAND_MICROPHONE_VOLUME_UP             , input::key::MicVolUp            }, // 26 Increase microphone volume.
                { APPCOMMAND_HELP                             , input::key::AppHelp             }, // 27 Open the Help dialog.
                { APPCOMMAND_FIND                             , input::key::AppFind             }, // 28 Open the Find dialog.
                { APPCOMMAND_NEW                              , input::key::AppNewWindow        }, // 29 Create a new window.
                { APPCOMMAND_OPEN                             , input::key::AppOpenWindow       }, // 30 Open a window.
                { APPCOMMAND_CLOSE                            , input::key::AppClose            }, // 31 Close the window (not the application).
                { APPCOMMAND_SAVE                             , input::key::AppSave             }, // 32 Save current document.
                { APPCOMMAND_PRINT                            , input::key::AppPrint            }, // 33 Print current document.
                { APPCOMMAND_UNDO                             , input::key::AppUndo             }, // 34 Undo last action.
                { APPCOMMAND_REDO                             , input::key::AppRedo             }, // 35 Redo last action.
                { APPCOMMAND_COPY                             , input::key::AppCopy             }, // 36 Copy the selection.
                { APPCOMMAND_CUT                              , input::key::AppCut              }, // 37 Cut the selection.
                { APPCOMMAND_PASTE                            , input::key::AppPaste            }, // 38 Paste
                { APPCOMMAND_REPLY_TO_MAIL                    , input::key::MailReply           }, // 39 Reply to a mail message.
                { APPCOMMAND_FORWARD_MAIL                     , input::key::MailForward         }, // 40 Forward a mail message.
                { APPCOMMAND_SEND_MAIL                        , input::key::MailSend            }, // 41 Send a mail message.
                { APPCOMMAND_SPELL_CHECK                      , input::key::AppSpellCheck       }, // 42 Initiate a spell check.
                { APPCOMMAND_DICTATE_OR_COMMAND_CONTROL_TOGGLE, input::key::AppSpeechMode       }, // 43 Toggles between two modes of speech input: dictation and command/control (giving commands to an application or accessing menus).
                { APPCOMMAND_MIC_ON_OFF_TOGGLE                , input::key::MicAirToggle        }, // 44 Toggle the microphone.
                { APPCOMMAND_CORRECTION_LIST                  , input::key::AppSpeechCorrection }, // 45 Brings up the correction list when a word is incorrectly identified during speech input.
                { APPCOMMAND_MEDIA_PLAY                       , input::key::MediaPlay           }, // 46 Begin playing at the current position. If already paused, it will resume. This is a direct PLAY command that has no state. If there are discrete Play and Pause buttons, applications should take action on this command as well as APPCOMMAND_MEDIA_PLAY_PAUSE.
                { APPCOMMAND_MEDIA_PAUSE                      , input::key::MediaPause          }, // 47 Pause. If already paused, take no further action. This is a direct PAUSE command that has no state. If there are discrete Play and Pause buttons, applications should take action on this command as well as APPCOMMAND_MEDIA_PLAY_PAUSE.
                { APPCOMMAND_MEDIA_RECORD                     , input::key::MediaRecord         }, // 48 Begin recording the current stream.
                { APPCOMMAND_MEDIA_FAST_FORWARD               , input::key::MediaFastForward    }, // 49 Increase the speed of stream playback. This can be implemented in many ways, for example, using a fixed speed or toggling through a series of increasing speeds.
                { APPCOMMAND_MEDIA_REWIND                     , input::key::MediaRewind         }, // 50 Go backward in a stream at a higher rate of speed. This can be implemented in many ways, for example, using a fixed speed or toggling through a series of increasing speeds.
                { APPCOMMAND_MEDIA_CHANNEL_UP                 , input::key::MediaChanUp         }, // 51 Increment the channel value, for example, for a TV or radio tuner.
                { APPCOMMAND_MEDIA_CHANNEL_DOWN               , input::key::MediaChanDown       }, // 52 Decrement the channel value, for example, for a TV or radio tuner.
                { APPCOMMAND_DELETE                           , input::key::AppDelete           }, // 53 Delete selected fragment.
                { APPCOMMAND_DWM_FLIP3D                       , input::key::DwmFlip3D           }, // 54 Trigger the Flip 3D window-switching interface.
            });
            auto fwd_map = std::array<si32, input::key::lastKey>{};
            auto rev_map = std::array<si32, key_list.size() + 1>{};
            for (auto [mediakey, keyid] : key_list)
            {
                fwd_map[keyid] = mediakey;
                rev_map[mediakey] = keyid;
            }
            return std::pair{ fwd_map, rev_map };
        }();
        si32 keybd_conv_keyid2media(si32 keyid)
        {
            auto valid = keyid > 0 && keyid < (si32)gui::window::mediakey_map.first.size();
            return valid ? mediakey_map.first[keyid] : 0;
        }
        si32 keybd_conv_media2keyid(si32 mediakey)
        {
            auto valid = mediakey > 0 && mediakey < (si32)gui::window::mediakey_map.second.size();
            return valid ? mediakey_map.second[mediakey] : input::key::undef;
        }
        bool keybd_read_media(si16 cmd, ui16 uDevice, ui16 dwKeys)
        {
            if constexpr (debugmode) log("%%Media key pressed: cmd=%% uDevice=%%, dwKeys=%%", prompt::gui, utf::to_hex(cmd), utf::to_hex(uDevice), utf::to_hex(dwKeys));
            switch (uDevice)
            {
                case FAPPCOMMAND_KEY:   // 0 User pressed a key.
                    //todo we only need to forward these events back into the system when they return untouched
                    //return true;
                    break;
                case FAPPCOMMAND_OEM:   // 0x1000 An unidentified hardware source generated the event. It could be a mouse or a keyboard event.
                case FAPPCOMMAND_MOUSE: // 0x8000 User clicked a mouse button.
                    return faux;
            }
            auto keycode = gui::window::keybd_conv_media2keyid(cmd);
            if (keycode != input::key::undef)
            {
                auto& keyrec = input::key::map::data(keycode);
                auto aheadMsg = MSG{};
                if (::PeekMessageW(&aheadMsg, (HWND)master.hWnd, WM_KEYDOWN, WM_KEYDOWN, PM_NOREMOVE) && (si32)aheadMsg.wParam == keyrec.vkey)
                {
                    if constexpr (debugmode) log("Suppress keypress duplication for '%%'", keyrec.name);
                }
                else
                {
                    auto& gear = *stream.gears;
                    gear.payload = input::keybd::type::keypress;
                    gear.keycode = keycode;
                    gear.virtcod = keyrec.vkey ? keyrec.vkey : vkey::packet;
                    gear.scancod = keyrec.scan;
                    gear.extflag = keyrec.extflag;
                    gear.xlayout = xlayout;
                    gear.cluster = {};
                    auto gen_event = [&](auto keystat)
                    {
                        gear.keystat = keystat;
                        chords.build(gear, [&](auto ext_vk, auto keyid){ return !keybd_test_pressed_ex(ext_vk, keyid); });
                        stream_keybd(gear);
                    };
                    gen_event(input::key::pressed);
                    gen_event(input::key::released);
                }
                return true; // The event is processed.
            }
            else
            {
                return faux; // The event is not processed.
            }
        }
        void window_make_focused_impl()  { ::SetFocus((HWND)master.hWnd); } // Calls WM_KILLFOCOS(prev) + WM_ACTIVATEAPP(next) + WM_SETFOCUS(next).
        void window_make_exposed()       { ::SetWindowPos((HWND)master.hWnd, HWND_TOP, 0, 0, 0, 0, SWP_NOSENDCHANGING | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_ASYNCWINDOWPOS); }     // SWP_ASYNCWINDOWPOS to avoid a deadlock if windproc is busy.
        void window_make_topmost(bool s) { ontop_state = s; ::SetWindowPos((HWND)master.hWnd, s ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_ASYNCWINDOWPOS); } //
        void window_make_foreground(ui32 target_id) //::AllowSetForegroundWindow(ASFW_ANY); } // Neither ::SetFocus() nor ::SetActiveWindow() can switch focus immediately.
        {
            ::SetForegroundWindow((HWND)(arch)target_id);
        }
        ui32 window_get_focused()
        {
            return (ui32)(arch)::GetForegroundWindow();
        }
        void window_shutdown() // Deadlock when SendMessageW synchronously calls focus() which locks UI mutex.
        {
            if (!shutdown_called.exchange(true))
            {
                ::PostMessageW((HWND)master.hWnd, WM_USER, ipc::pass_focus, NULL); // window_pass_focus();
                ::PostMessageW((HWND)master.hWnd, WM_CLOSE, NULL, NULL);
            }
        }
        void window_cleanup()
        {
            ::RemoveClipboardFormatListener((HWND)master.hWnd);
            ::PostQuitMessage(0);
        }
        fp2d mouse_get_pos()             { return fp2d{ winmsg.pt.x, winmsg.pt.y }; }
        void mouse_capture_impl()        { ::SetCapture((HWND)master.hWnd); }
        void mouse_release_impl()        { ::ReleaseCapture(); }
        bool mouse_catch_outside(si32 /*button_id*/ = {})
        {
            auto ok = faux;
            auto ctrl_click = ctrl_pressed()                                  // Detect Ctrl+LeftClick
                           && !master.effective_area.hittest(mouse_get_pos()) // outside our window.
                           && keybd_read_pressed(vkey::lbutton)               //
                           && mfocus.get_gear_focus();                        //
                           //&& (keybd_read_pressed(vkey::lbutton) || keybd_read_pressed(vkey::rbutton) || keybd_read_pressed(vkey::mbutton));
            if (ctrl_click) // Try to make group focus offer before we lose os focus.
            {
                if constexpr (debug_foci) log("Ctrl+Click outside the window");
                if (auto target_window = (ui32)(arch)::WindowFromPoint(winmsg.pt))
                {
                    auto [group_copy, contains] = mfocus.copy_group(target_window); // Note: Win32 changes focus on any click.
                    auto group_view = view{ (char*)group_copy.data(), group_copy.size() * sizeof(group_copy[0]) };
                    if (!contains) // Toggle focus.
                    {
                        if constexpr (debug_foci) log(ansi::clr(greenlt, " sending ipc::main_focus to hwnd=", utf::to_hex(target_window)));
                        if (window_post_message(target_window, ipc::main_focus, group_view)) // Try to join the target_window.
                        {
                            keybd_send_state_to(target_window);
                            mfocus.insert(target_window); // Self update.
                            send_join_focus_excluding(group_copy, target_window); // Update the rest of neighbors on success.
                            mouse_release();
                            ok = true;
                        }
                    }
                    else
                    {
                        if constexpr (debug_foci) log(ansi::clr(greenlt, " sending ipc::pass_focus to hwnd=", utf::to_hex(target_window)));
                        window_post_command(target_window, ipc::pass_focus);
                        ok = true;
                    }
                    if constexpr (debug_foci)
                    {
                        if (!ok) log(ansi::err("Failed to send the group focus command to hwnd=", utf::to_hex(target_window)));
                    }
                }
            }
            return ok;
        }
        void window_sync_taskbar(si32 new_state)
        {
            if (new_state == winstate::minimized) // In order to be in sync with winNT taskbar. Other ways don't work because explorer.exe tracks our window state on their side.
            {
                ::ShowWindow((HWND)master.hWnd, SW_MINIMIZE);
            }
            else if (new_state == winstate::maximized) // "ShowWindow(SW_MAXIMIZE)" makes the window transparent to the mouse when maximized to multiple monitors.
            {
                //todo It doesn't work that way. Sync with system ctx menu.
                //auto ctxmenu = ::GetSystemMenu((HWND)master.hWnd, FALSE);
                //::EnableMenuItem(ctxmenu, SC_RESTORE, MF_CHANGE | MF_ENABLED);
                //::EnableMenuItem(ctxmenu, SC_MAXIMIZE, MF_CHANGE | MF_GRAYED);
            }
            else
            {
                ::ShowWindow((HWND)master.hWnd, SW_RESTORE); // Trigger WM_SETFOCUS on win32.
            }
        }
        void sync_os_settings()
        {
            auto dt = ULONG{};
            ::SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &dt, FALSE);
            wdelta = std::max(WHEEL_DELTA / std::max((fp32)dt, 1.f), 1.f);
            auto a = TRUE;
            ::SystemParametersInfoA(SPI_GETCLIENTAREAANIMATION, 0, &a, 0);
            blinks.rate = a ? blinks.init : span::zero();
        }
        void window_initialize()
        {
            // Customize system ctx menu.
            auto closecmd = wide(100, '\0');
            auto ctxmenu = ::GetSystemMenu((HWND)master.hWnd, FALSE);
            auto datalen = ::GetMenuStringW(ctxmenu, SC_CLOSE, closecmd.data(), (si32)closecmd.size(), MF_BYCOMMAND);
            closecmd.resize(datalen);
            auto temp = utf::to_utf(closecmd);
            utf::replace_all(temp, "Alt+F4", "Esc");
            closecmd = utf::to_utf(temp);
            ::ModifyMenuW(ctxmenu, SC_CLOSE, MF_BYCOMMAND | MF_ENABLED | MF_STRING, SC_CLOSE, closecmd.data());
            //todo implement
            ::RemoveMenu(ctxmenu, SC_MOVE, MF_BYCOMMAND);
            ::RemoveMenu(ctxmenu, SC_SIZE, MF_BYCOMMAND);
            // The first ShowWindow call ignores explicit flags (like SW_SHOW) for the main window
            // and forces the visibility mode specified in STARTUPINFO by the OS (explorer.exe/lnk).
            auto mode = SW_SHOW;
            for (auto& l : layers)
            {
                auto& s = l.get();
                ::ShowWindow((HWND)s.hWnd, std::exchange(mode, SW_SHOWNA)); // Trigger WM_SETFOCUS on win32 if explorer.exe sets it visible.
            }
            ::AddClipboardFormatListener((HWND)master.hWnd); // It posts WM_CLIPBOARDUPDATE to sync clipboard anyway.
            sync_clipboard(); // Clipboard should be in sync at (before) startup.
        }

        cont window_recv_command(arch lParam)
        {
            auto lock = std::lock_guard{ repost_mutex };
            while (repost_queue.size())
            {
                auto payload = std::move(repost_queue.front());
                repost_queue.pop_front();
                if (payload.cmd == lParam) // Filter out broken payloads.
                {
                    return payload;
                }
            }
            return cont{};
        }
        si32 window_repost_message(arch lParam)
        {
            auto lock = std::lock_guard{ repost_mutex };
            auto& data = *(COPYDATASTRUCT*)lParam;
            auto command = (si32)data.dwData;
            auto rawdata = std::span{ (byte*)data.lpData, (size_t)data.cbData };
            auto payload = cont{ .cmd = command, .buf = { rawdata.begin(), rawdata.end() } }; // Make a copy (+allocation).
            payload.ptr = (decltype(payload.ptr))payload.buf.data();
            payload.len = (decltype(payload.len))payload.buf.size();
            repost_queue.emplace_back(std::move(payload));
            ::PostMessageW((HWND)master.hWnd, WM_USER, ipc::cmd_w_data, command);
            return command;
        }
        bool window_post_message(arch target_id, si32 command, view block = {})
        {
            if constexpr (debug_foci) if (command == ipc::main_focus)
            {
                auto target_list = std::span<ui32>{ (ui32*)block.data(), block.size() / sizeof(ui32) };
                auto s = utf::fprint("sending focus_group to id=%%:\n", utf::to_hex_0x(target_id));
                for (auto t : target_list) s += "  " + utf::to_hex_0x(t) + (t == master.hWnd ? " <- this\n" : "\n");
                log<faux>(s);
            }
            auto local_hwnd = (ui32)master.hWnd;
            auto state_data = COPYDATASTRUCT{ .dwData = (ui32)command, .cbData = (DWORD)block.size(), .lpData = (void*)block.data() };
            auto result = DWORD_PTR{};
            auto ok = ::SendMessageTimeoutW((HWND)target_id, WM_COPYDATA, (WPARAM)local_hwnd, (LPARAM)&state_data,
                                                                        SMTO_ABORTIFHUNG | SMTO_NORMAL, 100, &result); // 100ms timeout to avoid any deadlocks.
            return ok && command == (si32)result;
        }
        void window_post_command(arch target, si32 command, arch lParam = {})
        {
            ::PostMessageW((HWND)target, WM_USER, command, lParam);
        }
        void focus_enqueue(bool new_state)
        {
            keybd_read_vkstat(); // It must be called on the current thread.
            if constexpr (debug_foci) log("focus_enqueue: %% state=%% ctrl_pressed()=%%", ipc::str(ipc::wmsg_focus), new_state, ctrl_pressed());
            if (!new_state)
            {
                keybd_reset_deadkey(); // Force reset deadkey state if it is. Windows doesn't reset deadkey state when refocusing but all other platforms do.
                mouse_release(); // Reset our capture state to ensure reliable re-capture.
            }
            else if (ctrl_pressed()) // Case where the mouse hovers over the next group focused window.
            {
                mouse_capture(by::keybd); // ReCapture mouse if Ctrl modifier is pressed (to catch Ctrl+AnyClick outside the window).
            }
            activated_by_ctrl_click = !(mfocus.is_os_focused() && mfocus.focused()); // To ignore mouse click until refocus be handled from queue.
            if (mfocus.try_set_os_focused(new_state, window_get_focused())) // Repost if not refocused.
            {
                if constexpr (debug_foci) log("  do focus event repost...");
                window_post_command(master.hWnd, ipc::wmsg_focus, new_state);
            }
        }
        rect window_get_fs_area(rect window_area)
        {
            auto enum_proc = [](HMONITOR /*unnamedParam1*/, HDC /*unnamedParam2*/, LPRECT monitor_rect_ptr, LPARAM pair_ptr)
            {
                auto& r = *monitor_rect_ptr;
                auto& [fs_area, wn_area] = *(std::pair<rect, rect>*)pair_ptr;
                auto hw_rect = rect{{ r.left, r.top }, { r.right - r.left, r.bottom - r.top }};
                if (wn_area.trim(hw_rect)) fs_area |= hw_rect;
                return TRUE;
            };
            auto area_pair = std::pair<rect, rect>{{}, window_area };
            ::EnumDisplayMonitors(NULL, nullptr, enum_proc, (LPARAM)&area_pair);
            return area_pair.first;
        }
        void enable_acrylic(HWND hwnd, argb tint_color)
        {
            struct accent_policy
            {
                enum
                {
                    accent_disabled                   = 0,
                    accent_enable_gradient            = 1,
                    accent_enable_transparentgradient = 2,
                    accent_enable_blurbehind          = 3, // Generic Blur (Aero).
                    accent_enable_acrylicblurbehind   = 4, // Acrylic (Windows 10+).
                    accent_invalid_state              = 5,
                };

                si32 accent_state;
                si32 accent_flags;
                ui32 gradient_clr; // Tinting color (ABGR).
                si32 animation_id;
            };
            struct window_composition_attrib_data
            {
                enum
                {
                    wca_accent_policy = 19, // Window background effects.
                };

                si32  attr;
                void* data;
                si32  size;
            };
            auto SetWindowCompositionAttribute = (BOOL(_stdcall*)(HWND, window_composition_attrib_data*))::GetProcAddress(::GetModuleHandleA("user32.dll"), "SetWindowCompositionAttribute");
            if (SetWindowCompositionAttribute)
            {
                auto policy = accent_policy{ .accent_state = accent_policy::accent_enable_acrylicblurbehind,
                                             .accent_flags = 2, // '2': use gradient_clr.
                                             .gradient_clr = tint_color.token,
                                             .animation_id = 0 };
                auto data = window_composition_attrib_data{ .attr = window_composition_attrib_data::wca_accent_policy,
                                                            .data = &policy,
                                                            .size = (si32)sizeof(policy) };
                SetWindowCompositionAttribute(hwnd, &data);
            }
        }
        bool layer_create(layer& s, twod win_coord = {}, twod grid_size = {}, dent border_dent = {}, twod cell_size = {})
        {
            auto window_proc = [](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
            {
                //log("\tmsg=", utf::to_hex(msg), " wP=", utf::to_hex(wParam), " lP=", utf::to_hex(lParam), " hwnd=", utf::to_hex(hWnd));
                auto w = (window*)::GetWindowLongPtrW(hWnd, GWLP_USERDATA);
                if (!w) return ::DefWindowProcW(hWnd, msg, wParam, lParam);
                auto stat = LRESULT{};
                static auto hi = [](auto n){ return (si32)(si16)((n >> 16) & 0xffff); };
                static auto lo = [](auto n){ return (si32)(si16)((n >> 0 ) & 0xffff); };
                static auto xbttn = [](auto wParam){ return hi(wParam) == XBUTTON1 ? bttn::xbutton1 : bttn::xbutton2; };
                static auto moved = [](auto lParam){ auto& p = *((WINDOWPOS*)lParam); return !(p.flags & SWP_NOMOVE); };
                static auto coord = [](auto lParam){ auto& p = *((WINDOWPOS*)lParam); return twod{ p.x, p.y }; };
                static auto hover_win = HWND{};
                static auto hover_rec = TRACKMOUSEEVENT{ .cbSize = sizeof(TRACKMOUSEEVENT), .dwFlags = TME_LEAVE, .dwHoverTime = HOVER_DEFAULT };
                switch (msg)
                {
                    case WM_MOUSEMOVE:        if (std::exchange(hover_win, hWnd) != hover_win) ::TrackMouseEvent((hover_rec.hwndTrack = hWnd, &hover_rec));
                                              w->mouse_moved();                                  break; //todo mouse events are broken when IME is active (only work on lower rotated monitor half). TSF message pump?
                    case WM_TIMER:            w->timer_event(wParam);                            break;
                    case WM_MOUSELEAVE:       w->mouse_leave(); hover_win = {};                  break;
                    case WM_LBUTTONDOWN:      w->mouse_press(bttn::left,    true);               break;
                    case WM_LBUTTONUP:        w->mouse_press(bttn::left,    faux);               break;
                    case WM_RBUTTONDOWN:      w->mouse_press(bttn::right,   true);               break;
                    case WM_RBUTTONUP:        w->mouse_press(bttn::right,   faux);               break;
                    case WM_MBUTTONDOWN:      w->mouse_press(bttn::middle,  true);               break;
                    case WM_MBUTTONUP:        w->mouse_press(bttn::middle,  faux);               break;
                    case WM_XBUTTONDOWN:      w->mouse_press(xbttn(wParam), true);               break;
                    case WM_XBUTTONUP:        w->mouse_press(xbttn(wParam), faux);               break;
                    case WM_MOUSEWHEEL:       w->mouse_wheel((fp32)hi(wParam), 0);               break;
                    case WM_MOUSEHWHEEL:      w->mouse_wheel(-(fp32)hi(wParam), 1);              break;
                    case WM_CAPTURECHANGED:   w->mouse_catch_outside();                          break; // Catch outside clicks.
                    case WM_ACTIVATEAPP:      if (wParam == TRUE) w->window_make_focused();      break; // Do focus explicitly: Sometimes WM_SETFOCUS follows WM_ACTIVATEAPP, sometime not. explorer.exe gives us focus (w/o WM_SETFOCUS) when other window minimizing.
                    case WM_SETFOCUS:         if (wParam != (arch)hWnd) w->focus_enqueue(true);  break; // Don't refocus. ::SetFocus calls twice wnd_proc(WM_KILLFOCUS+WM_SETFOCUS).
                    case WM_KILLFOCUS:        if (wParam != (arch)hWnd) w->focus_enqueue(faux);  break; // Don't refocus.
                    case WM_COPYDATA:         stat = w->window_repost_message(lParam);           break; // Repost an asynchronously received (via ::SendMessage) message with data (make it sync).
                    case WM_USER:             stat = w->run_command(wParam, lParam);             break; // Receive command.
                    case WM_CLIPBOARDUPDATE:  w->book_clipboard();                               break; // Schedule clipboard update.
                    case WM_INPUTLANGCHANGE:  w->keybd_sync_layout();                            break;
                    case WM_APPCOMMAND:
                    {
                        auto cmd     = GET_APPCOMMAND_LPARAM(lParam);
                        auto uDevice = GET_DEVICE_LPARAM(lParam);
                        auto dwKeys  = GET_KEYSTATE_LPARAM(lParam);
                        if constexpr (debugmode) log("WM_APPCOMMAND: cmd=%% uDevice=%% dwKeys=%% wParam=%% lParam=%%", utf::to_hex(cmd), utf::to_hex(uDevice), utf::to_hex(dwKeys), utf::to_hex(wParam), utf::to_hex(lParam));
                        if (!w->keybd_read_media(cmd, uDevice, dwKeys))
                        {
                            stat = ::DefWindowProcW(hWnd, msg, wParam, lParam);
                        }
                        else
                        {
                            stat = TRUE;
                        }
                        //todo it doesn't work in any way
                        //if (uDevice == 0xF000 || !w->keybd_read_media(cmd, uDevice, dwKeys)) // Forward media keys to outside if unhandled or unknown. We mark the uDevice with 0xF000 if the mediakey event is unhandled.
                        //{
                        //    if (uDevice == 0xF000) lParam = (LPARAM)MAKELONG(dwKeys, cmd); // Reset uDevice to 0x0000.
                        //    if constexpr (debugmode) log("  returned mediakey sent outside.... wParam=%% lParam=%%", utf::to_hex(wParam), utf::to_hex(lParam));
                        //    stat = ::DefWindowProcW(hWnd, msg, wParam, lParam);
                        //}
                        //else
                        //{
                        //    stat = TRUE;
                        //}
                        break;
                    }
                    case WM_SETTINGCHANGE:    w->sync_os_settings();                             break;
                    case WM_WINDOWPOSCHANGED: if (moved(lParam)) w->check_window(coord(lParam)); break; // Check moving only. Windows moves our layers the way they wants without our control.
                    case WM_DISPLAYCHANGE:
                    case WM_DEVICECHANGE:     w->check_fsmode();                                 break; // Restore from maximized mode if resolution changed.
                    case WM_DESTROY:          w->window_cleanup();                               break;
                    case WM_SYSCOMMAND: switch (wParam & 0xFFF0) { case SC_MINIMIZE: w->sys_command(syscmd::minimize); return stat;
                                                                   case SC_MAXIMIZE: w->sys_command(syscmd::maximize); return stat;
                                                                   case SC_RESTORE:  w->sys_command(syscmd::restore);  return stat;
                                                                   case SC_CLOSE:    w->sys_command(syscmd::close);    return stat;
                                                                   //todo implement
                                                                   //case SC_MOVE:         w->sys_command(syscmd::move);         return stat;
                                                                   //case SC_MONITORPOWER: w->sys_command(syscmd::monitorpower); return stat;
                                                                   default: stat = TRUE; // An application should return zero only if it processes this message.
                                                                 } break; // Taskbar ctx menu to change the size and position.
                    //case WM_INITMENU: //todo The application can perform its own checking or graying by responding to the WM_INITMENU message that is sent before any menu is displayed.
                    //case WM_PAINT:   /*w->check_dx3d_state();*/ stat = ::DefWindowProcW(hWnd, msg, wParam, lParam); break; //dx3d specific
                    //case WM_MOUSEACTIVATE: stat = MA_NOACTIVATE; break; // Suppress window auto focus by mouse. Note: window always loses focus on any click outside.
                    //case WM_ENDSESSION:
                    //    if (wParam && alive.exchange(faux))
                    //    {
                    //             if (lParam & ENDSESSION_CLOSEAPP) os::signals::place(os::signals::close);
                    //        else if (lParam & ENDSESSION_LOGOFF)   os::signals::place(os::signals::logoff);
                    //        else                                   os::signals::place(os::signals::shutdown);
                    //    }
                    //    break;
                    default: stat = ::DefWindowProcW(hWnd, msg, wParam, lParam); break;
                }
                w->sys_command(syscmd::update);
                return stat;
            };
            static auto wc_defwin = WNDCLASSW{ .lpfnWndProc = ::DefWindowProcW, .lpszClassName = L"vtm_decor" };
            static auto wc_window = WNDCLASSW{ .lpfnWndProc = window_proc, /*.cbWndExtra = 2 * sizeof(LONG_PTR),*/ .hCursor = ::LoadCursorW(NULL, (LPCWSTR)IDC_ARROW), .lpszClassName = L"vtm" };
            static auto reg = ::RegisterClassW(&wc_defwin) && ::RegisterClassW(&wc_window);
            if (!reg)
            {
                log("%%window class registration error: %ec%", prompt::gui, ::GetLastError());
                return faux;
            }
            auto& wc = cell_size ? wc_window : wc_defwin;
            auto owner = (HWND)master.hWnd;
            if (cell_size)
            {
                auto use_default_size = grid_size == dot_mx;
                auto use_default_coor = win_coord == dot_mx;
                if (use_default_size || use_default_coor) // Request size and position by creating a fake window.
                {
                    if (use_default_coor) win_coord = { CW_USEDEFAULT, CW_USEDEFAULT };
                    if (use_default_size) grid_size = { CW_USEDEFAULT, CW_USEDEFAULT };
                    else                  grid_size *= cell_size;
                    auto r = RECT{};
                    auto h = ::CreateWindowExW(0, wc_defwin.lpszClassName, 0, WS_OVERLAPPEDWINDOW, win_coord.x, win_coord.y, grid_size.x, grid_size.y, 0, 0, 0, 0);
                    ::GetWindowRect(h, &r);
                    ::DestroyWindow(h);
                    win_coord = twod{ r.left, r.top };
                    grid_size = twod{ r.right - r.left, r.bottom - r.top };
                    if (!grid_size) grid_size = cell_size * twod{ 80, 25 };
                }
                else grid_size *= cell_size;
            }
            auto hWnd = ::CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | (wc.hCursor ? 0 : WS_EX_TRANSPARENT),
                                          wc.lpszClassName, owner ? nullptr : wc.lpszClassName, // Title.
                                          /*WS_VISIBLE: it is invisible to suppress messages until initialized | */
                                          WS_POPUP | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
                                          win_coord.x, win_coord.y,
                                          grid_size.x, grid_size.y,
                                          owner, 0, 0, 0);
            if (!hWnd)
            {
                log("%%Window creation error: %ec%", prompt::gui, ::GetLastError());
                return faux;
            }
            else if (cell_size)
            {
                ::SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)(window*)this);
                //todo enable_acrylic(hWnd, argb{ 0x40'ff0000 });
            }
            s.hWnd = (arch)hWnd;
            s.hdc = (arch)::CreateCompatibleDC(NULL); // Only current thread owns created CompatibleDC.
            if (cell_size)
            {
                grid_size /= cell_size;
                s.effective_area = rect{ win_coord, grid_size * cell_size } + border_dent;
            }
            return true;
        }
    };
}

#elif !defined(__APPLE__)

namespace netxs::gui
{
    struct window : winbase
    {
        struct mouse_state_t
        {
            fp2d prev_coor{};
            fp32 prev_step{};
            bool prev_edge{};

            auto _filter_x11_mouse_bug(twod max_coor, fp2d next_coor, si32 max_diagonal, bool active)
            {
                auto dc = next_coor - prev_coor;
                auto next_step = dc.x * dc.x + dc.y * dc.y;
                auto next_edge = (next_coor.x <= 0.0
                               || next_coor.y <= 0.0 || next_coor.x >= max_coor.x
                                                     || next_coor.y >= max_coor.y);
                if (!active)
                {
                    //log(ansi::clr(cyanlt, utf::fprint("%%Free movement: prev_coor=%% prev_step=%% next_coor=%% next_step=%% ratio=%%", prompt::x11,
                    //    prev_coor, prev_step, next_coor, next_step, next_step * next_step / prev_step)));
                    prev_step = next_step;
                    prev_coor = next_coor;
                    prev_edge = next_edge;
                    return faux;
                }
                auto k = !prev_edge && next_edge ? 0.1f : 10.0f;
                auto fake_step = next_step * next_step > k * max_diagonal * prev_step;
                //if (!fake_step && next_edge)
                //{
                //    log(ansi::clr(tint::yellowlt, utf::fprint("%%  Missed fake: prev_coor=%% prev_step=%% next_coor=%% next_step=%%  %% < %%", prompt::x11,
                //    prev_coor, prev_step, next_coor, next_step, next_step * next_step, k * max_diagonal * prev_step)));
                //}
                if (fake_step)
                {
                    //log(ansi::err("%%Fake movement: prev_coor=%% prev_step=%% next_coor=%% next_step=%%  %% > %%"), prompt::x11, prev_coor, prev_step, next_coor, next_step, next_step * next_step, k * max_diagonal * prev_step);
                }
                else
                {
                    //log("%%Fair movement: prev_coor=%% prev_step=%% next_coor=%% next_step=%%  %% < %%", prompt::x11, prev_coor, prev_step, next_coor, next_step, next_step * next_step, k * max_diagonal * prev_step);
                    prev_coor = next_coor;
                    prev_step = next_step;
                    prev_edge = next_edge;
                }
                return fake_step;
            }
        };
        struct peer_state
        {
            ui32   serial{};
            size_t received_bytes{};
            byts   received_data;
        };
        struct x11_key_type_t
        {
            using key_type_desc = x11::req::xkb::get_map::reply::key_type_desc;
            using xkb_kt_map_entry = x11::req::xkb::get_map::reply::key_type_desc::xkb_kt_map_entry;
            using mods_desc = x11::req::xkb::get_map::reply::key_type_desc::mods_desc;

            key_type_desc                 behavior;
            std::vector<xkb_kt_map_entry> map_entries; // [behavior.num_map_entries]
            std::vector<mods_desc>        preserve_entries; // [behavior.num_map_entries]
        };
        struct kb_layout_t
        {
            struct key_sym_t
            {
                byte                layout_wrap_mode;
                byte                layout_count;
                byte                behavior_type;
                byte                width;
                std::array<ui32, 8> syms; // 8: Level1Shift..Level8Shift
            };
            std::array<key_sym_t, 256> key_syms{};
            si32                       key_count{};
            si32                       latin_key_count{};
            bool is_latin() { return latin_key_count > 'Z' - 'A'; }
        };
        struct incr_transfer_t
        {
            size_t current_pos{};  // Current offset in bytes.
            text   data;           // Clipboard temp copy.
            ui32   requester_id{}; // Peer window id.
            ui32   property_id{};  // Peer property id.
            ui32   target_id{};    // Data format id (UTF8_STRING/STRING).
            ui32   time{};         // Copy time stamp.
        };

        using modifier_map_t = x11::req::xkb::get_map::reply::modifier_map;

        x11::session_t& session = *x11::session_ptr; // window: Current X11 session state.

        mouse_state_t                        mouse_state;            // window: Filter for chaotic mouse movements in xwl.
        fp2d                                 current_mouse_pos;      // window: Current mouse coor.
        ui16                                 master_pointer_id{};    // window: Master mouse device id for mouse capturing/releasing.
        ui16                                 captured_pointer_id{};  // window: Lasted captured master mouse device id.
        bool                                 is_hovered_window{};    // window: Visible window is hovered by mouse pointer.
        bool                                 is_foreground_window{}; // window: Master (fg) window is foreground window (or=1).
        twod                                 hidden_coor;            // window: Safe coordinates where hidden windows can be moved.
        flag                                 block_mouse_movement{}; // window: Flag blocking mouse movement event processing (discarding).
        std::unordered_map<ui32, peer_state> recv_buffers;           // window: Buffers for receiving fragmented messages from neighboring windows (multifocus).
        std::atomic<ui64>                    current_msc{};          // window: Current media stream counter value (for  vblank synchronization).

        ui32                        led_state{};             // window: X11 keyboard LED state (CapsLock/NumLock/ScrollLock).
        std::array<byte, 32>        vkstat{};                // window: X11 keyboard virtual keys state. 8 bit * 32 = 256 keys.
        std::vector<x11_key_type_t> key_types;               // window: X11 key behavior type list.
        std::array<kb_layout_t, 4>  layouts;                 // window: Keyboard layout list.
        modifier_map_t              modifier_map{};          // window: Dynamic modifier bit bindings for compose processing.
        std::array<byte, 256>       keycode_to_vkey{};       // window: Latin keycodes to vkey lut.
        std::array<byte, 256>       vkey_to_keycode{};       // window: vkey to national keycodes lut.
        std::array<std::array<byte, 4>, input::key::lastKey> key_all_to_keycode{};    // window: key ALL to keycode bits lut (max 4 bits).
        x11::compose                compose{ modifier_map }; // window: POSIX Compose state machine.

        std::unordered_map<ui32, std::jthread> timer_threads; // window: Timer threads.
        std::mutex                             timer_mutex;   // window: Timer mutex.

        si32 wm_resized_count{}; // window: Number of requests executed to modify the geometry of wm-layers.
        ui32 last_x11_timestamp{}; // window: The last user input timestamp.

        flag                       we_clipboard_owner{}; // window: We are the clipboard owner.
        std::list<incr_transfer_t> incr_transfer;        // window: Current INCR transfers.

        window(auto&& ...Args)
            : winbase{ Args... }
        {
            _recalc_layer_offsets();
        }

        auto _recalc_layer_offsets() -> std::array<bits, std::tuple_size_v<decltype(layers)>>
        {
            auto prev_images = std::array<bits, std::tuple_size_v<decltype(layers)>>{};
            auto large_step = session.shm_buffer.len / 3;
            auto small_step = large_step / 3;
            auto current_offset = 0u;
            auto set_limits = [&](si32 i, ui32 shm_limit)
            {
                auto align = [](ui32 offset){ return (ui32)(offset + 15) & ~15; }; // 4bit aligning.
                auto& l = layers[i].get();
                prev_images[i] = l.data;
                l.shm_offset = current_offset;
                auto new_limit = align(shm_limit);
                l.shm_pixel_limit = new_limit / sizeof(argb);
                current_offset += new_limit;
            };
            set_limits(0, large_step);
            set_limits(1, large_step);
            set_limits(2, small_step);
            set_limits(3, small_step);
            set_limits(4, small_step);
            if constexpr (debugmode) log("shm_size=%% l0=%% l1=%% l2=%% l3=%% l4=%%", session.shm_buffer.len,
                layers[0].get().shm_offset,
                layers[1].get().shm_offset,
                layers[2].get().shm_offset,
                layers[3].get().shm_offset,
                layers[4].get().shm_offset);
            return prev_images;
        }
        auto _check_if_mouse_moved(fp2d coor, bool forced) //todo: Workaround: Master's root coords are broken when windows are intensively moved in the most of linux distributions (even query_pointer affected).
        {
            if (current_mouse_pos != coor && (forced || !block_mouse_movement.load(std::memory_order_acquire)))
            {
                mouse_state._filter_x11_mouse_bug(session.x11_display_size - dot_11, coor, session.x11_diagonal, stream.m.buttons && session.wl_present); // wl_present: no need to check in pure X11 session.
                if (current_mouse_pos != mouse_state.prev_coor)
                {
                    current_mouse_pos = mouse_state.prev_coor;
                    mouse_moved();
                    return true;
                }
            }
            return faux;
        }
        void _blit_wm_layer(text& batch_buffer, layer& s, rect visible_area, std::optional<ui16>& seq_num_any)
        {
            if (auto target_area = s.allocated_area.trim(visible_area).trim(s.unfocused_area))
            {
                // Render content.
                auto r = target_area;
                auto dest_coor = r.coor - s.unfocused_area.coor;
                r.coor -= s.allocated_area.coor;
                auto dirty_offset = s.shm_offset + r.coor.y * s.allocated_area.size.x * sizeof(ui32);
                seq_num_any = session.accumrq(batch_buffer, x11::req::shm::put_image
                {
                    .major_opcode = session.shm_major_opcode,
                    .drawable     = (ui32)s.wm_hWnd,
                    .gc_id        = (ui32)s.wm_hdc,
                    .total_width  = (ui16)s.allocated_area.size.x,
                    .total_height = (ui16)s.allocated_area.size.y,
                    .src_x        = (ui16)r.coor.x,
                    .src_y        = (ui16)0,        // Use 0, because dirty_offset already points to the required line Y.
                    .src_width    = (ui16)r.size.x, // Dirty rect size.
                    .src_height   = (ui16)r.size.y, //
                    .dst_x        = (si16)dest_coor.x, // Window dest coor.
                    .dst_y        = (si16)dest_coor.y, //
                    .shm_seg_id   = session.shm_buffer.xid,
                    .offset       = (ui32)dirty_offset, // New data start.
                });
                if (seq_num_any.has_value())
                {
                    session.set_seq_num(seq_num_any.value());
                }
            }
            else
            {
                // Leave it transparent.
            }
        }
        auto _session_workarea()
        {
            return session.workarea ? session.workarea : rect{ dot_00, session.x11_display_size };
        }
        void _wm_layer_present(text& batch_buffer, layer& s, std::optional<ui16>& seq_num_any)
        {
            if (s.unfocused_area.size == dot_00) return; // Don't touch uninitialized wm layers.
            auto window_moved = std::exchange(s.presented_area.coor, s.allocated_area.coor) != s.presented_area.coor;
            auto window_resized = std::exchange(s.presented_area.size, s.live ? s.allocated_area.size : dot_11) != s.presented_area.size;
            if (window_moved || window_resized) // Request wm-layer resize. And go to wait for ConfigureNotify.
            {
                auto target_area = s.presented_area.trim(_session_workarea());
                session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.wm_hWnd },
                                            x11::req::configure_window::payload{ .x      = (ui16)target_area.coor.x,
                                                                                 .y      = (ui16)target_area.coor.y,
                                                                                 .width  = (ui16)target_area.size.x,
                                                                                 .height = (ui16)target_area.size.y });
            }
            else if (s.unfocused_area.size > dot_11 && s.live) // Update wm-layer in place.
            {
                if (auto target_area = s.unfocused_area.trim(_session_workarea()))
                {
                    for (auto r : s.sync)
                    {
                        r.trimby(target_area);
                        if (r)
                        {
                            auto dest_coor = r.coor - s.unfocused_area.coor;
                            r.coor -= s.allocated_area.coor;
                            auto dirty_offset = s.shm_offset + r.coor.y * s.allocated_area.size.x * sizeof(ui32);
                            seq_num_any = session.accumrq(batch_buffer, x11::req::shm::put_image
                            {
                                .major_opcode = session.shm_major_opcode,
                                .drawable     = (ui32)s.wm_hWnd,
                                .gc_id        = (ui32)s.wm_hdc,
                                .total_width  = (ui16)s.allocated_area.size.x,
                                .total_height = (ui16)s.allocated_area.size.y,
                                .src_x        = (ui16)r.coor.x,
                                .src_y        = (ui16)0,        // Use 0, because dirty_offset already points to the required line Y.
                                .src_width    = (ui16)r.size.x, // Dirty rect size.
                                .src_height   = (ui16)r.size.y, //
                                .dst_x        = (si16)dest_coor.x, // Window dest coor.
                                .dst_y        = (si16)dest_coor.y, //
                                .shm_seg_id   = session.shm_buffer.xid,
                                .offset       = (ui32)dirty_offset, // New data start.
                            });
                        }
                    }
                }
                if (seq_num_any.has_value())
                {
                    session.set_seq_num(seq_num_any.value());
                }
            }
            s.sync.clear();
        }
        void _wait_next_vblank()
        {
            if (session.wl_present) // On WL: Skip exactly one frame for smooth resizing on 60Hz monitors.
            {
                std::this_thread::sleep_for(x11::vbi); // This is the only way to sync with vblank on WL.
            }
            else // Wait next vblank in pure X11 session.
            {
                // Get current msc.
                auto n = ui16{};
                session.send_batch([&](auto& batch_buffer)
                {
                    n = session.sequence_counter + netxs::ui16max / 2; // Use parallel sequence to avoid interference.
                    session.accumrq(batch_buffer, x11::req::xpresent::notify_msc{ .major_opcode  = session.xpresent_major_opcode,
                                                                                  .window_id     = (ui32)master.fg_hWnd,
                                                                                  .serial        = n,
                                                                                  .target_msc    = 0 });
                    session.received_replies[n].store(true, std::memory_order_release);
                });
                //auto k0 = datetime::now();
                //log(ansi::clr(tint::greenlt, "start synchronization (serial=%%): current_time=%%"), n, k0);
                session.sync_reply(n, x11::vbi); // Wait for the current msc.
                //auto k1 = datetime::now();
                //log(ansi::clr(tint::greenlt, "got current msc (serial=%%): current_time=%% spent=%%ms current_msc=%%"), n, k1, datetime::round<si32>(k1 - k0), current_msc);
                // Skip exactly one next frame (skip the current frame).
                session.send_batch([&](auto& batch_buffer)
                {
                    n = session.sequence_counter + netxs::ui16max / 2;
                    auto target_msc = current_msc + 1; // Next vblank.
                    session.accumrq(batch_buffer, x11::req::xpresent::notify_msc{ .major_opcode  = session.xpresent_major_opcode,
                                                                                  .window_id     = (ui32)master.fg_hWnd,
                                                                                  .serial        = n,
                                                                                  .target_msc    = target_msc });
                    session.received_replies[n].store(true, std::memory_order_release);
                });
                session.sync_reply(n, x11::vbi, 1ms); // Wait next vblank.
                //auto k2 = datetime::now();
                //log(ansi::clr(tint::greenlt, "got vblank (serial=%%): current_time=%% spent=%%ms current_msc=%%"), n, k1, datetime::round<si32>(k2 - k0), current_msc);
            }
        }
        void _hide_fg_layer(text& batch_buffer, layer& s)
        {
            //s.presented_area = rect{ hidden_coor, dot_11 };
            session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd }, // Hide layer in order to avoid any destroying animation.
                                        x11::req::configure_window::payload{ .x      = (ui16)hidden_coor.x,
                                                                             .y      = (ui16)hidden_coor.y,
                                                                             .width  = 1,
                                                                             .height = 1 });
            // Put transparent pixel to the upper-left corner (the one visible window dot at hidden_coor).
            session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.fg_hWnd,
                                                                .gc_id       = (ui32)s.fg_hdc });
        }
        void _hide_fg_layers() // Hide and collapse fg-layers.
        {
            session.send_batch([&](auto& batch_buffer)
            {
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    _hide_fg_layer(batch_buffer, s);
                }
            });
        }
        void _set_focus(ui32 window_id, ui32 requestor_win_id = {}) // Acquire/forward input focus.
        {
            if constexpr (debug_foci) log("  _set_focus(): dest=%%", utf::to_hex_0x(window_id));
            // This doesn't work (focus is immediately returned back by WM).
            //session.sendrq(x11::req::set_input_focus{ .window_id = window_id,
            //                                          //.time      = 0 });
            //                                          .time      = last_x11_timestamp });
            if (!requestor_win_id) requestor_win_id = (ui32)master.hWnd;
            session.sendrq(x11::req::send_event{ .destination_id = session.root_window_id,
                                                 .event_mask     = 0x00180000, // SubstructureNotifyMask | SubstructureRedirectMask
                                                 .event_type     = x11::event::ClientMessage,
                                                 .originator_id  = window_id,
                                                 .message_type   = session.atom_net_active_window,
                                                 .serial         = 1u,                 // source: 1 - app, 2 - pager/taskbar
                                                 .command        = last_x11_timestamp, // timestamp
                                                 .lParam         = requestor_win_id });// requestor_win
        }
        auto _is_foreground_window()
        {
            return is_foreground_window;
        }
        void _trigger_to_update_alwaysontop(text& batch_buffer, layer& s) // Trigger for reordering the system-wide windows with enabled AlwaysOnTop, if any exist.
        {
            session.accumrq(batch_buffer, x11::req::change_property{ .window_id = session.root_window_id,
                                                                     .property  = session.atom_vtm_always_on_top,
                                                                     .type      = session.atom_window },
                                                            (ui32)s.wm_hWnd);
        }
        void _toggle_foreground()
        {
            auto seq_num_any = std::optional<ui16>{};
            auto lock_ui = bell::sync();
            if (_is_foreground_window())
            {
                session.send_batch([&](auto& batch_buffer) // Update fg/bg-layers.
                {
                    for (auto& l : layers)
                    {
                        auto& s = l.get();
                        auto& cur_size = s.allocated_area.size;
                        auto target_area = rect{ hidden_coor, s.live ? cur_size : dot_11 };
                        session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd },
                                                    x11::req::configure_window::payload{ .x      = (ui16)target_area.coor.x,
                                                                                         .y      = (ui16)target_area.coor.y,
                                                                                         .width  = (ui16)target_area.size.x,
                                                                                         .height = (ui16)target_area.size.y,
                                                                                         .stack_mode = x11::req::configure_window::Above });
                        // Restore bg-layer's z-order.
                        target_area.size = dot_11;
                        session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.bg_hWnd },
                                                    x11::req::configure_window::payload{ .x      = (ui16)target_area.coor.x,
                                                                                         .y      = (ui16)target_area.coor.y,
                                                                                         .width  = (ui16)target_area.size.x,
                                                                                         .height = (ui16)target_area.size.y,
                                                                                         .stack_mode = x11::req::configure_window::Above });
                        if (s.live)
                        {
                            auto r = rect{ dot_00, cur_size };
                            auto dirty_offset = s.shm_offset;
                            seq_num_any = session.accumrq(batch_buffer, x11::req::shm::put_image
                            {
                                .major_opcode = session.shm_major_opcode,
                                .drawable     = (ui32)s.fg_hWnd,
                                .gc_id        = (ui32)s.fg_hdc,
                                .total_width  = (ui16)cur_size.x,
                                .total_height = (ui16)cur_size.y,
                                .src_x        = (ui16)r.coor.x,
                                .src_y        = (ui16)0,        // Use 0, because dirty_offset already points to the required line Y.
                                .src_width    = (ui16)r.size.x, // Dirty rect size.
                                .src_height   = (ui16)r.size.y, //
                                .dst_x        = (si16)r.coor.x, // Window dest coor.
                                .dst_y        = (si16)r.coor.y, //
                                .shm_seg_id   = session.shm_buffer.xid,
                                .offset       = (ui32)dirty_offset, // New data start.
                            });
                            s.presented_area = s.allocated_area;
                            session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd, },
                                                        x11::req::configure_window::payload{ .x = (ui16)s.presented_area.coor.x,
                                                                                             .y = (ui16)s.presented_area.coor.y });
                        }
                    }
                    // Configure mouse input (GNOME/Mutter bug workaround: do it after all window transformation).
                    //wm_hWnd will be set in event::Expose.
                    session.set_mouse_input(batch_buffer, master.fg_hWnd, master.live);
                    session.set_mouse_input(batch_buffer, master.bg_hWnd, faux);
                    _trigger_to_update_alwaysontop(batch_buffer, master);
                    if (seq_num_any.has_value())
                    {
                        session.set_seq_num(seq_num_any.value());
                    }
                });
                if (seq_num_any.has_value())
                {
                    session.sync_reply(seq_num_any.value(), x11::vbi);
                }
                _wait_next_vblank(); // Wait for the fg-layers become visible.
                session.send_batch([&](auto& batch_buffer) // Hide wm-layers.
                {
                    for (auto& l : layers)
                    {
                        auto& s = l.get();
                        // Request wm-layer resize. And go to wait for ConfigureNotify.
                        session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.wm_hWnd, },
                                                    x11::req::configure_window::payload{ .width  = 1,
                                                                                         .height = 1 });
                    }
                });
            }
            else // if (!_is_foreground_window())
            {
                wm_resized_count = 0;
                session.send_batch([&](auto& batch_buffer) // Show wm-layers.
                {
                    for (auto& l : layers)
                    {
                        auto& s = l.get();
                        s.presented_area = rect{ s.allocated_area.coor, s.live ? s.allocated_area.size : dot_11};
                        auto target_area = s.presented_area.trim(_session_workarea());
                        if (!s.live || !target_area) // Hide fg-layer immediately.
                        {
                            _hide_fg_layer(batch_buffer, s);
                            target_area.size = dot_11;
                        }
                        s.unfocused_area = {};
                        // Request wm-layer resize. And go to wait for ConfigureNotify.
                        wm_resized_count++;
                        session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.wm_hWnd },
                                                    x11::req::configure_window::payload{ .x      = (ui16)target_area.coor.x,
                                                                                         .y      = (ui16)target_area.coor.y,
                                                                                         .width  = (ui16)target_area.size.x,
                                                                                         .height = (ui16)target_area.size.y });
                    }
                    //wm_hWnd will be set in event::Expose.
                    session.set_mouse_input(batch_buffer, master.bg_hWnd, faux); // GNOME/Mutter bug workaround: do it after all window transformation.
                    session.set_mouse_input(batch_buffer, master.fg_hWnd, faux); //
                });
            }
        }
        auto _check_foreground_state()
        {
            auto new_state = fsmode != winstate::minimized && (ontop_state || mfocus.focused());
            auto changed = std::exchange(is_foreground_window, new_state) != is_foreground_window;
            if (changed)
            {
                _toggle_foreground();
            }
            return changed;
        }
        auto _check_has_vtmx_property(arch target_id)
        {
            return !!session.sync_get_window_property_type(target_id, session.atom_vtmx);
        }
        void _post_command(arch target_id, si32 command, arch lParam = {})
        {
            if (target_id)
            {
                if constexpr (debugmode) log("_post_command: seq=%% target_id=%% command=%%", session.sync_sequence_counter + (ui16)1, utf::to_hex_0x(target_id), command);
                session.syncrq(x11::req::send_event{ .destination_id = (ui32)target_id,
                                                     .event_type     = x11::event::ClientMessage,
                                                     .originator_id  = 0,
                                                     .message_type   = session.atom_vtmx,
                                                     .command        = (ui32)command,
                                                     .lParam         = (ui32)lParam }); // wParam, lParam.
            }
        }
        auto _wait_reply(ui16 serial)
        {
            auto result = 0u;
            auto ev = x11::event::any{};
            while (session.sync_x11connection->recv_all((char*)&ev, sizeof(ev)).size() == sizeof(ev))
            {
                auto type = ev.type & 0x7F;
                if (session._sync_filter_unexpected(ev) && type == x11::event::ClientMessage)
                {
                    auto reply = netxs::start_lifetime_as<x11::req::send_event::reply>(ev);
                    if (reply.serial       == serial
                     && reply.message_type == session.atom_vtmx
                     && reply.command      == (ui32)ipc::send_reply)
                    {
                        result = reply.lParam; // Got reply.
                        break;
                    }
                }
            }
            return result;
        }
        bool _post_message(arch target_id, si32 command, view block, auto wait_proc)
        {
            if (target_id && _check_has_vtmx_property(target_id)) // Check if destination can reply (has "VTMX" atom).
            {
                auto lock = std::lock_guard{ session.sync_mutex };
                auto serial = (ui16)(session.sync_sequence_counter + 1);
                if constexpr (debugmode) log("_post_message: command=%% (%%) block.size()=%% seq=%%", ipc::str(command), command, block.size(), session.sync_sequence_counter + (ui16)1);
                auto ptr = block.data();
                auto len = block.size();
                auto packet = x11::req::send_event{ .destination_id = (ui32)target_id,
                                                    .event_type     = x11::event::ClientMessage,
                                                    .originator_id  = session.sync_msg_window_id,
                                                    .message_type   = session.atom_vtmx,
                                                    .serial         = serial,
                                                    .command        = (ui32)ipc::cmd_w_data,
                                                    .lParam         = (ui32)(len + sizeof(ui32)/*command*/) };
                packet.data32[0] = (ui32)command;
                if (len > 0)
                {
                    auto step = std::min(sizeof(ui32), len);
                    std::memcpy((char*)&packet.data32[1], ptr, step);
                    len -= step;
                    ptr += step;
                }
                session.syncrq(session.sync_buffer, packet);
                while (len)
                {
                    auto step = std::min(len, sizeof(ui32) * 6);
                    std::memcpy(&packet.message_type, ptr, step);
                    if (len < sizeof(ui32) * 6)
                    {
                        std::memset((char*)&packet.message_type + len, 0, sizeof(ui32) * 6 - len);
                    }
                    len -= step;
                    ptr += step;
                    session.syncrq(session.sync_buffer, packet);
                }
                session.sync_x11connection->send(session.sync_buffer);
                session.sync_buffer.clear();
                wait_proc(serial);
                return true;
            }
            return faux;
        }
        void _keybd_request_state() // Request pressed keys and leds.
        {
            auto lock = std::lock_guard{ session.sync_mutex };
            //if constexpr (debugmode) log("query_keymap and get_keyboard_control: seq1=%% seq2=%%", session.sync_sequence_counter + (ui16)1, session.sync_sequence_counter + (ui16)2);
            auto seq_num1 = session.syncrq(session.sync_buffer, x11::req::query_keymap{}); // Request pressed keys.
            auto seq_num2 = session.syncrq(session.sync_buffer, x11::req::xkb::get_state{ .major_opcode = session.xkb_major_opcode }); // Request led state.
            session.sync_x11connection->send(session.sync_buffer);
            session.sync_buffer.resize(x11::recv_packet_size);
            while (session.sync_x11connection->recv_all(session.sync_buffer.data(), x11::recv_packet_size).size() == x11::recv_packet_size)
            {
                auto ev = netxs::start_lifetime_as<x11::event::any>(session.sync_buffer.data());
                auto type = ev.type & 0x7F;
                if (type == x11::event::Error)
                {
                    log(ansi::err("%%Get keyboard state error: %%"), prompt::x11, session.get_error(ev));
                }
                else if (type == x11::event::Reply || type == x11::event::GenericEvent)
                {
                    //if constexpr (debugmode) log("got reply: seq=%% ev.length=%% ev.length*4=%% type=%%", ev.sequence, ev.length, ev.length * 4, type);
                    if (ev.length)
                    {
                        auto rest = ev.length * 4;
                        auto start = session.sync_buffer.size();
                        session.sync_buffer.resize(start + rest);
                        auto q = session.sync_x11connection->recv_all(session.sync_buffer.data() + start, rest);
                        if (q.size() != rest)
                        {
                            if constexpr (debugmode) log(ansi::err("%%Get keyboard state error: Unexpected reply length: recv.size=%%\n"), prompt::x11, q.size(),
                                utf::buffer_to_hex(view{ session.sync_buffer.data(), start + q.size() }, true));
                            break;
                        }
                    }
                    if (type == x11::event::Reply)
                    {
                        if (ev.sequence == seq_num1)
                        {
                            auto reply = netxs::start_lifetime_as<x11::req::query_keymap::reply>(session.sync_buffer.data());
                            //if constexpr (debugmode) log("recieved vkstat");
                            std::memcpy(vkstat.data(), &reply.keys, vkstat.size());
                        }
                        else if (ev.sequence == seq_num2)
                        {
                            auto reply = netxs::start_lifetime_as<x11::req::xkb::get_state::reply>(session.sync_buffer.data());
                            //if constexpr (debugmode) log("recieved led_bits=%% current_layout=%%", utf::to_bin(reply.locked_mods), (si32)reply.group);
                            _set_keyboard_led_state(reply.locked_mods);
                        }
                    }
                    session.sync_buffer.resize(x11::recv_packet_size);
                }
                if (ev.sequence == seq_num2) break;
            }
            session.sync_buffer.clear();
        }
        void _set_keyboard_led_state(auto state)
        {
            led_state = state;
        }
        void _parse_layouts(qiew q)
        {
            auto reply = netxs::start_lifetime_as<x11::req::xkb::get_map::reply>(q.data());
            //if constexpr (debugmode) log(" layout: payload_size=%% present_mask=%% min_key=%% max_key=%%", q.size(), utf::to_bin(reply.present), (si32)reply.min_key_code, (si32)reply.max_key_code);
            q.remove_prefix(sizeof(reply));
            keycode_to_vkey = {};
            vkey_to_keycode = {};
            layouts         = {}; // Clear layout buffers.
            //if constexpr (debugmode) log("Parse keyboard layouts");
            if (reply.present & x11::req::xkb::KeyTypesMask)
            {
                //if constexpr (debugmode) log("1. KeyTypesMask: first_type=%% num_types=%% total_types=%%", (si32)reply.first_type, (si32)reply.num_types, (si32)reply.total_types);
                window::key_types.resize(reply.total_types);
                auto index = (si32)reply.first_type;
                for (auto& kt : window::key_types)
                {
                    kt.behavior = netxs::start_lifetime_as<decltype(kt.behavior)>(q.data());
                    if constexpr (faux && debugmode) log("  key behavior %%: ", index++,
                        "\n             mask=", utf::to_bin(kt.behavior.mask),
                        "\n        real_mods=", utf::to_bin(kt.behavior.real_mods),
                        "\n     virtual_mods=", utf::to_bin(kt.behavior.virtual_mods),
                        "\n       num_levels=", (si32)kt.behavior.num_levels,
                        "\n  num_map_entries=", (si32)kt.behavior.num_map_entries,
                        "\n         preserve=", (si32)kt.behavior.preserve
                    );
                    q.remove_prefix(sizeof(kt.behavior));
                    kt.map_entries.resize(kt.behavior.num_map_entries);
                    auto entry_index = 0;
                    for (auto& me : kt.map_entries)
                    {
                        me = netxs::start_lifetime_as<std::decay_t<decltype(me)>>(q.data());
                        if constexpr (faux && debugmode) log("\t map_entry %%: ", entry_index++,
                            "\n\t         active=", (si32)me.active,
                            "\n\t      mods_mask=", utf::to_bin(me.mods_mask),
                            "\n\t          level=", (si32)me.level,
                            "\n\t      real_mods=", utf::to_bin(me.real_mods),
                            "\n\t   virtual_mods=", utf::to_bin(me.virtual_mods)
                        );
                        q.remove_prefix(sizeof(me));
                    }
                    if (kt.behavior.preserve)
                    {
                        kt.preserve_entries.resize(kt.behavior.num_map_entries);
                        auto size = kt.behavior.num_map_entries * sizeof(x11::req::xkb::get_map::reply::key_type_desc::mods_desc);
                        std::memcpy(kt.preserve_entries.data(), q.data(), size);
                        q.remove_prefix(size);
                        if constexpr (faux && debugmode)
                        {
                            auto index = 0;
                            for (auto& m : kt.preserve_entries)
                            {
                                log("\t\t preserve_entry %%: ", index++,
                                "\n\t\t           mask=", utf::to_bin(m.mask),
                                "\n\t\t      real_mods=", utf::to_bin(m.real_mods),
                                "\n\t\t    virtualMods=", utf::to_bin(m.virtual_mods));
                            }
                        }
                    }
                }
            }
            if (reply.present & x11::req::xkb::KeySymsMask)
            {
                //if constexpr (debugmode) log("2. KeySymsMask: first_key_sym=%% total_syms=%% num_key_syms=%%", (si32)reply.first_key_sym, (si32)reply.total_syms, (si32)reply.num_key_syms);
                auto max_key_code = reply.first_key_sym + reply.num_key_syms;
                for (auto key_code = (si32)reply.first_key_sym; key_code < max_key_code; key_code++)
                {
                    auto key_desc = netxs::start_lifetime_as<x11::req::xkb::get_map::reply::key_sym_map_desc>(q.data());
                    auto num_groups = (byte)(key_desc.group_info & x11::req::xkb::get_map::reply::key_sym_map_desc::GroupCountMask);
                    auto wrap_mode  = (byte)(key_desc.group_info & x11::req::xkb::get_map::reply::key_sym_map_desc::GroupsWrapMask);
                    auto wrap_str   = wrap_mode == x11::req::xkb::get_map::reply::key_sym_map_desc::Wrap_WrapIntoRange     ? "Wrap"
                                    : wrap_mode == x11::req::xkb::get_map::reply::key_sym_map_desc::Wrap_ClampIntoRange    ? "Clamp"
                                    : wrap_mode == x11::req::xkb::get_map::reply::key_sym_map_desc::Wrap_RedirectIntoRange ? "Redirect"
                                                                                                                           : "unknown";
                    if constexpr (faux && debugmode)
                    {
                        log("key_syms: keyCode=%% kt_index=%%/%%/%%/%% group_info=%% g_count=%% g_wrap=%% width=%% n_syms=%%",
                            (si32)key_code, (si32)key_desc.kt_index[0], (si32)key_desc.kt_index[1], (si32)key_desc.kt_index[2], (si32)key_desc.kt_index[3],
                            utf::to_bin(key_desc.group_info), (si32)num_groups, wrap_str,
                            (si32)key_desc.width, (si32)key_desc.num_syms);
                    }
                    q.remove_prefix(sizeof(key_desc));
                    // Peek led modifiers for block 3.
                    if (auto peek_keysym = netxs::start_lifetime_as<ui32>(q.data()))
                    if (auto virtcode = x11::key::base_keysym_to_vkey(peek_keysym))
                    {
                        keycode_to_vkey[key_code] = virtcode;
                        vkey_to_keycode[virtcode] = key_code;
                    }
                    for (auto layout_index = 0u; layout_index < layouts.size(); layout_index++) // Fill existing layout buffers.
                    {
                        auto& l = layouts[layout_index];
                        auto& key_rec = l.key_syms[key_code];
                        key_rec.behavior_type    = key_desc.kt_index[layout_index];
                        key_rec.layout_wrap_mode = wrap_mode;
                        key_rec.layout_count     = num_groups;
                        key_rec.width            = key_desc.width;
                        if (layout_index < num_groups && key_desc.width)
                        {
                            auto shift0_keysym = netxs::start_lifetime_as<ui32>(q.data());
                            l.key_count++;
                            if (shift0_keysym >= 'a' && shift0_keysym <= 'z') l.latin_key_count++;
                            for (auto i = 0; i < key_desc.width; i++)
                            {
                                auto keysym = netxs::start_lifetime_as<ui32>(q.data());
                                key_rec.syms[i] = keysym;
                                if constexpr (faux && debugmode)
                                {
                                    log<faux>("  %% %%", utf::debase437(utf::to_utf_from_code(x11::key::sym_to_unicode(keysym))), utf::to_hex(keysym));
                                    if (i == key_desc.width - 1) log("");
                                }
                                q.remove_prefix(sizeof(ui32));
                            }
                        }
                    }
                }
                if constexpr (faux && debugmode)
                {
                    log("Layouts:");
                    auto i = 0;
                    for (auto& l : layouts)
                    {
                        log("  layout %%: key_count=%% latin_key_count=%%", i++, l.key_count, l.latin_key_count);
                    }
                }
            }
            if (reply.present & x11::req::xkb::ModifierMapMask)
            {
                assert(q.size() >= reply.total_mod_map_keys);
                auto count = reply.total_mod_map_keys;
                while (count--)
                {
                    auto key_code = (byte)q.pop_front();
                    auto mod_mask = (byte)q.pop_front();
                    auto vkey_id  = keycode_to_vkey[key_code];
                         if (vkey_id == vkey::numlock                          ) modifier_map.num_lock    |= mod_mask;
                    else if (vkey_id == vkey::capslock                         ) modifier_map.caps_lock   |= mod_mask;
                    else if (vkey_id == vkey::scrllock                         ) modifier_map.scroll_lock |= mod_mask;
                    else if (vkey_id == vkey::lctrl  || vkey_id == vkey::rctrl ) modifier_map.ctrl        |= mod_mask;
                    else if (vkey_id == vkey::lalt   || vkey_id == vkey::ralt  ) modifier_map.alt         |= mod_mask;
                    else if (vkey_id == vkey::lshift || vkey_id == vkey::rshift) modifier_map.shift       |= mod_mask;
                    else if (vkey_id == vkey::lsuper || vkey_id == vkey::rsuper) modifier_map.super       |= mod_mask;
                    else if (vkey_id == vkey::lmeta  || vkey_id == vkey::rmeta ) modifier_map.meta        |= mod_mask;
                    else if (vkey_id == vkey::lhyper || vkey_id == vkey::rhyper) modifier_map.hyper       |= mod_mask;
                }
                if constexpr (faux && debugmode) log("3. ModifierMapMask: first_mod_map_key=%% num_mod_map_keys=%% total_mod_map_keys=%%", (si32)reply.first_mod_map_key, (si32)reply.num_mod_map_keys, (si32)reply.total_mod_map_keys,
                    "\n     num_mask=", utf::to_bin((byte)modifier_map.num_lock   ),
                    "\n    caps_mask=", utf::to_bin((byte)modifier_map.caps_lock  ),
                    "\n  scroll_mask=", utf::to_bin((byte)modifier_map.scroll_lock),
                    "\n    ctrl_mask=", utf::to_bin((byte)modifier_map.ctrl       ),
                    "\n     alt_mask=", utf::to_bin((byte)modifier_map.alt        ),
                    "\n   shift_mask=", utf::to_bin((byte)modifier_map.shift      ),
                    "\n   super_mask=", utf::to_bin((byte)modifier_map.super      ),
                    "\n    meta_mask=", utf::to_bin((byte)modifier_map.meta       ),
                    "\n   hyper_mask=", utf::to_bin((byte)modifier_map.hyper      ));
            }
        }
        void _keybd_load_layouts()
        {
            auto lock = std::lock_guard{ session.sync_mutex };
            //if constexpr (debugmode) log("_keybd_load_layouts: seq=%%", session.sync_sequence_counter + (ui16)1);
            auto seq_num = session.syncrq(session.sync_buffer, x11::req::xkb::get_map{ .major_opcode  = session.xkb_major_opcode,
                                                                                       .first_key_sym = session.s.min_keycode,
                                                                                       .num_key_syms  = (byte)(session.s.max_keycode - session.s.min_keycode + 1) });
            session.sync_x11connection->send(session.sync_buffer);
            session.sync_buffer.resize(x11::recv_packet_size);
            while (session.sync_x11connection->recv_all(session.sync_buffer.data(), x11::recv_packet_size).size() == x11::recv_packet_size)
            {
                auto ev = netxs::start_lifetime_as<x11::event::any>(session.sync_buffer.data());
                auto type = ev.type & 0x7F;
                if (type == x11::event::Error)
                {
                    log(ansi::err("%%Get keyboard layout error: %%"), prompt::x11, session.get_error(ev));
                }
                else if (type == x11::event::Reply || type == x11::event::GenericEvent)
                {
                    //if constexpr (debugmode) log("got reply: seq=%% ev.length=%% ev.length*4=%% type=%%", ev.sequence, ev.length, ev.length * 4, type);
                    if (ev.length)
                    {
                        auto rest = ev.length * 4;
                        auto start = session.sync_buffer.size();
                        session.sync_buffer.resize(start + rest);
                        auto q = session.sync_x11connection->recv_all(session.sync_buffer.data() + start, rest);
                        if (q.size() != rest)
                        {
                            //if constexpr (debugmode) log(ansi::err("%%Get keyboard state error: Unexpected reply length: recv.size=%%\n"), prompt::x11, q.size(),
                            //    utf::buffer_to_hex(view{ session.sync_buffer.data(), start + q.size() }, true));
                            break;
                        }
                    }
                    if (type == x11::event::Reply && ev.sequence == seq_num)
                    {
                        _parse_layouts(session.sync_buffer);
                    }
                    session.sync_buffer.resize(x11::recv_packet_size);
                }
                if (ev.sequence == seq_num) break;
            }
            session.sync_buffer.clear();
        }
        auto _keybd_find_latin_layout() // Find any installed latin-based keyboard layout.
        {
            auto latin_hkl = 0u;
            auto i = 0u;
            while (i < layouts.size()) // Iterate over user's layouts.
            {
                if (layouts[i].is_latin())
                {
                    latin_hkl = i;
                    break;
                }
                i++;
            }
            if constexpr (debugmode)
            if (i == layouts.size())
            {
                log("Latin-based keyboard layout not found");
            }
            return (arch)latin_hkl;
        }
        auto _wrap_layout(auto& base_key, byte target_group)
        {
            auto layout_count = std::max((byte)1, base_key.layout_count);
            if (target_group >= layout_count) // Figure out the target layout (group).
            {
                using key_sym_map_desc = x11::req::xkb::get_map::reply::key_sym_map_desc;
                if (base_key.layout_wrap_mode == key_sym_map_desc::Wrap_WrapIntoRange)
                {
                    target_group = target_group % layout_count;
                }
                else if (base_key.layout_wrap_mode == key_sym_map_desc::Wrap_ClampIntoRange)
                {
                    target_group = layout_count - 1;
                }
                else if (base_key.layout_wrap_mode == key_sym_map_desc::Wrap_RedirectIntoRange)
                {
                    target_group = 0;
                }
            }
            return target_group;
        }
        auto _get_keysym(si32 keycode, arch layout_id)
        {
            auto& base_key = layouts[0].key_syms[(byte)keycode]; // The key properties are the same across all groups.
            auto target_layout = _wrap_layout(base_key, (byte)layout_id & 3);
            auto target_keysym = layouts[target_layout].key_syms[(byte)keycode].syms[0];
            return target_keysym;
        }
        auto _process_shift_level(byte keycode, ui16 modifiers, byte global_layout_id)
        {
            struct result
            {
                ui32 keysym;
                ui16 compose_mods; // Modifiers left after shifting.
            };

            auto& base_key = layouts[0].key_syms[keycode]; // The key properties are the same across all groups.
            if (base_key.width == 0)
            {
                return result{ 0u, modifiers }; // Key has no symbols.
            }
            auto target_group = _wrap_layout(base_key, global_layout_id);
            auto& group_key_rec = layouts[target_group].key_syms[keycode];
            auto type_idx = group_key_rec.behavior_type;
            if (type_idx >= key_types.size())
            {
                return result{ group_key_rec.syms[0], modifiers }; // Unknown key type. Return Level1 symbol for the group.
            }
            auto& kt = key_types[type_idx];
            auto target_level = 0b00; // Level 0 by default.
            auto consumed_mods = ui16{};
            auto preserved_mods = ui16{};
            if (auto effective_mods = modifiers & kt.behavior.mask) // Filter modifiers by mask.
            {
                auto matched_rule_idx = -1;
                for (auto i = 0; i < (si32)kt.map_entries.size(); ++i) // Looking for the level shift rule.
                {
                    auto& me = kt.map_entries[i];
                    if (me.active && me.mods_mask == effective_mods)
                    {
                        target_level = std::min((si32)me.level, group_key_rec.width - 1);
                        matched_rule_idx = i;
                        break;
                    }
                }
                consumed_mods = kt.behavior.mask;
                if (matched_rule_idx != -1 && kt.behavior.preserve && (size_t)matched_rule_idx < kt.preserve_entries.size()) // Has a table of preserved modifiers.
                {
                    preserved_mods = kt.preserve_entries[matched_rule_idx].mask;
                }
            }
            auto compose_mods = (ui16)((modifiers & ~consumed_mods) | preserved_mods);
            return result{ group_key_rec.syms[target_level], compose_mods };
        }
        void _keybd_peek_layout(byte keycode, byte modifiers, byte layout_id, text& shifted, text& unshift)
        {
            shifted.clear();
            unshift.clear();
            if (keycode)
            {
                auto unshift_mods = modifiers & ~modifier_map.shift;
                auto res_unshift = _process_shift_level(keycode, unshift_mods, layout_id);
                if (res_unshift.keysym)
                {
                    auto unicode = x11::key::sym_to_unicode(res_unshift.keysym);
                    if (unicode) unshift = utf::to_utf_from_code(unicode);
                }
                auto shift_mods = modifiers | modifier_map.shift;
                auto res_shift = _process_shift_level(keycode, shift_mods, layout_id);
                if (res_shift.keysym)
                {
                    auto unicode = x11::key::sym_to_unicode(res_shift.keysym);
                    if (unicode) shifted = utf::to_utf_from_code(unicode);
                }
            }
        }
        //todo unify with win32
        void _keybd_send_state(byte keycode = {},
                               si32 key_all = {},
                               byte modifiers = {},
                               byte layout_id = {},
                               si32 virtcod = {},
                               si32 keystat = {},
                               si32 scancod = {},
                               bool extflag = {},
                               view cluster = {})
        {
            auto state = keybd_test_state();
            auto changed = std::exchange(keymod, state) != keymod;
            keybd_test_ctrl();
            auto& gear = *stream.gears;
            if ((changed || gear.ctlstat != keymod))
            {
                gear.ctlstat = keymod;
                if (stream.m.enabled == hids::stat::ok)
                {
                    stream.m.ctlstat = keymod;
                    stream.m.timecod = datetime::now();
                    stream.m.changed++;
                    stream.mouse(stream.m); // Fire mouse event to update kb modifiers.
                }
            }
            gear.payload = input::keybd::type::keypress;
            gear.extflag = extflag;
            gear.virtcod = virtcod;
            gear.scancod = scancod;
            _keybd_peek_layout(keycode, modifiers, layout_id, gear.shifted, gear.unshift);
            if ((gear.keystat == input::key::released || key_all != gear.keycode) && keystat == input::key::repeated) keystat = input::key::pressed; // LeftMod+RightMod press is treated by the Windows OS as a repeated LeftMod.
            gear.keystat = keystat;
            gear.keycode = key_all;
            gear.xlayout = xlayout;
            gear.cluster = cluster;
            if constexpr (debugmode) log("shifted='%%' unshift='%%'", utf::debase<faux, faux>(gear.shifted), utf::debase<faux, faux>(gear.unshift));
            //if constexpr (debugmode) log("key_all=%% virtcod=0x%% scancod=0x%% extflag=%%", key_all, utf::to_hex(virtcod), utf::to_hex(scancod), extflag);
            //todo switch to r/lshift, r/lctrl, r/lalt
            auto repeat_ctrl = keystat == input::key::repeated && (virtcod == vkey::shift    || virtcod == vkey::ctrl    || virtcod == vkey::alt
                                                                || virtcod == vkey::capslock || virtcod == vkey::numlock || virtcod == vkey::scrllock
                                                                || virtcod == vkey::lsuper   || virtcod == vkey::rsuper  || virtcod == vkey::altgr);
            //keybd_print_vkstat("keybd_send_state");
            if (changed || (!repeat_ctrl && (scancod != 0 || !cluster.empty()))) // We don't send repeated modifiers.
            {
                chords.build(gear, [&](auto ext_vk, auto keyid){ return !keybd_test_pressed_ex(ext_vk, keyid); });
                stream_keybd(gear);
            }
        }

        void clipboard_set(input::clipdata& /*new_clipdata*/)
        {
            we_clipboard_owner = true;
            session.send_batch([&](auto& batch_buffer) // Just notify we are the owner.
            {
                session.accumrq(batch_buffer, x11::req::set_selection_owner{ .owner_id     = (ui32)master.wm_hWnd,
                                                                             .selection_id = session.atom_clipboard,
                                                                             .time         = last_x11_timestamp });
            });
        }
        void clipboard_get(input::clipdata& prev_clipdata)
        {
            if (!we_clipboard_owner)
            {
                prev_clipdata = session.get_clipboard();
                prev_clipdata.set();
            }
        }
        bool keybd_test_pressed(si32 virtcod, si32 key_all = 0)
        {
            return keybd_test_pressed_ex(virtcod, key_all);
        }
        bool keybd_test_pressed_ex(si32 /*ext_virtcod*/, si32 key_all)
        {
            auto& slots = key_all_to_keycode[key_all];
            return (slots[0] && netxs::get_bit(vkstat, slots[0]))
                || (slots[1] && netxs::get_bit(vkstat, slots[1]))
                || (slots[2] && netxs::get_bit(vkstat, slots[2]))
                || (slots[3] && netxs::get_bit(vkstat, slots[3]));
        }
        bool keybd_test_toggled(si32 virtcod)
        {
                 if (virtcod == vkey::numlock ) return led_state &= modifier_map.num_lock;
            else if (virtcod == vkey::capslock) return led_state &= modifier_map.caps_lock;
            else if (virtcod == vkey::scrllock) return led_state &= modifier_map.scroll_lock;
            else                                return faux;
        }
        bool keybd_read_pressed(si32 virtcod, si32 key_all = 0)
        {
            _keybd_request_state();
            return keybd_test_pressed_ex(virtcod, key_all);
        }
        si32 keybd_test_state()
        {
            auto state = 0;
            if (keybd_test_pressed_ex(vkey::lshift, input::key::LeftShift )) state |= mods::LShift;
            if (keybd_test_pressed_ex(vkey::rshift, input::key::RightShift)) state |= mods::RShift;
            if (keybd_test_pressed_ex(vkey::lctrl , input::key::LeftCtrl  )) state |= mods::LCtrl;
            if (keybd_test_pressed_ex(vkey::rctrl , input::key::RightCtrl )) state |= mods::RCtrl;
            if (keybd_test_pressed_ex(vkey::lalt  , input::key::LeftAlt   )) state |= mods::LAlt;
            if (keybd_test_pressed_ex(vkey::ralt  , input::key::RightAlt  )) state |= mods::RAlt;
            if (keybd_test_pressed_ex(vkey::lsuper, input::key::LeftSuper )) state |= mods::LSuper;
            if (keybd_test_pressed_ex(vkey::rsuper, input::key::RightSuper)) state |= mods::RSuper;
            if (keybd_test_pressed_ex(vkey::lhyper, input::key::LeftHyper )) state |= mods::LHyper;
            if (keybd_test_pressed_ex(vkey::rhyper, input::key::RightHyper)) state |= mods::RHyper;
            if (keybd_test_pressed_ex(vkey::lmeta , input::key::LeftMeta  )) state |= mods::LMeta;
            if (keybd_test_pressed_ex(vkey::rmeta , input::key::RightMeta )) state |= mods::RMeta;
            if (keybd_test_toggled(vkey::capslock)) state |= mods::CapsLock;
            if (keybd_test_toggled(vkey::scrllock)) state |= mods::ScrollLock;
            if (keybd_test_toggled(vkey::numlock )) state |= mods::NumLock;
            return state;
        }
        si32 keybd_read_state()
        {
            _keybd_request_state();
            auto state = keybd_test_state();
            return state;
        }
        void keybd_sync_shift(bool /*async*/) {}
        si32 keybd_conv_keyid2media(si32 /*keyid*/) { return 0; }
        si32 keybd_conv_media2keyid(si32 /*mediakey*/) { return input::key::undef; }
        bool keybd_read_media(si16 /*cmd*/, ui16 /*uDevice*/, ui16 /*dwKeys*/) { return 0; }
        void keybd_load_vkstat(view new_vkstat)
        {
            if (new_vkstat.size() == sizeof(vkstat))
            {
                std::memcpy(vkstat.data(), new_vkstat.data(), sizeof(vkstat));
            }
        }
        void keybd_print_vkstat(text s)
        {
            s += "\n    x0 x1 x2 x3 x4 x5 x6 x7 x8 x9 xA xB xC xD xE xF"s;
            for (auto i : std::views::iota(0, 256))
            {
                if (i % 16 == 0)
                {
                    s += ansi::nil().add("\n ");
                    utf::to_hex<true>(i, s, 2);
                    s += ' ';
                }
                auto k = netxs::get_bit(vkstat, i);
                if (k) s += ansi::fgc(tint::greenlt);
                else   s += ansi::nil();
                s += utf::to_hex(i, 2) + ' ';
                i++;
            }
            log(s);
        }
        void keybd_wipe_vkstat()
        {
            vkstat = {};
        }
        void keybd_read_vkstat() // Loading without sending. Will be sent after the focus bus is turned on.
        {
            _keybd_request_state();
            //keybd_print_vkstat("keybd_read_vkstat");
            //tslink.set_focus();
        }
        view keybd_view_vkstat()
        {
            auto vkstat_shadow = view{ (char*)vkstat.data(), vkstat.size() * sizeof(vkstat[0]) };
            return vkstat_shadow;
        }
        void _keybd_turn_layout(ui32 layout_id)
        {
            if (layout_id >= layouts.size()) layout_id = 0;
            auto native_changed = std::exchange(xlayout, layout_id) != xlayout;
            auto latin_changed = faux;
            if (layouts[layout_id].is_latin())
            {
                latin_changed = std::exchange(hkl_latin, layout_id) != hkl_latin;
            }
            else
            {
                latin_changed = std::exchange(hkl_latin, _keybd_find_latin_layout()) != hkl_latin;
            }
            // Refill key_all_to_keycode[key_all] lookup table.
            if (latin_changed)
            {
                key_all_to_keycode = {};
                for (auto keycode = 0; keycode < 256; keycode++)
                {
                    if (auto latin_keysym = _get_keysym(keycode, hkl_latin))
                    if (auto latin_keyall = input::key::xkb_to_all(latin_keysym))
                    {
                        auto placed = faux;
                        for (auto& slot : key_all_to_keycode[latin_keyall])
                        {
                            if (slot == 0)
                            {
                                slot = (byte)keycode;
                                placed = true;
                                break;
                            }
                        }
                        if (!placed) log(ansi::err("%%No more slots to store keycode duplicates for the '%%' key.", prompt::x11, x11::key::sym_to_name(latin_keysym)));
                        //if constexpr (debugmode) log("latin_keysym=0x%% keycode=0x%% latin_keyall=%% name=%%", utf::to_hex(latin_keysym), utf::to_hex(keycode), latin_keyall, x11::key::sym_to_name(latin_keysym));
                    }
                }
            }
            // Refill vkey_to_keycode[virtcode] lookup table.
            if (native_changed)
            {
                vkey_to_keycode = {};
                for (auto keycode = 0; keycode < 256; keycode++)
                {
                    if (auto native_keysym = _get_keysym(keycode, layout_id))
                    if (auto virtcod = x11::key::base_keysym_to_vkey(native_keysym))
                    {
                        vkey_to_keycode[virtcod] = keycode;
                    }
                }
            }
        }
        void keybd_turn_layout(ui32 layout_id)
        {
            _keybd_turn_layout(layout_id);
            log("%%Keyboard layout changed to ", prompt::gui, utf::adjust(utf::to_hex(layout_id), 8, "0", true));
            winbase::keybd_sync_layout();
        }
        bool layer_create(layer& s, twod win_coord = {}, twod grid_size = {}, dent border_dent = {}, twod cell_size = {})
        {
            auto is_master = &s == &master;
            if (is_master)
            {
                auto use_default_size = grid_size == dot_mx;
                auto use_default_coor = win_coord == dot_mx;
                if (use_default_coor)
                {
                    win_coord = session.default_window_area.coor;
                }
                if (use_default_size)
                {
                    grid_size = session.default_window_area.size / cell_size + dot_11;
                }
                grid_size *= cell_size;
            }
            s.fg_hWnd = session.new_resource_id();
            s.fg_hdc  = session.new_resource_id();
            s.bg_hWnd = session.new_resource_id();
            s.bg_hdc  = session.new_resource_id();
            s.wm_hWnd = session.new_resource_id();
            s.wm_hdc  = session.new_resource_id();
            if (is_master)
            {
                session.wm_window_id = (ui32)master.wm_hWnd; // ==s.wm_hWnd
                grid_size /= cell_size;
                s.effective_area = rect{ win_coord, grid_size * cell_size } + border_dent;
            }
            session.send_batch([&](auto& batch_buffer)
            {
                session.create_window(batch_buffer, master.fg_hWnd, s.fg_hWnd, s.fg_hdc, is_master, true);
                session.create_window(batch_buffer, master.bg_hWnd, s.bg_hWnd, s.bg_hdc, is_master, true);
                session.create_window(batch_buffer, master.wm_hWnd, s.wm_hWnd, s.wm_hdc, is_master, faux);
            });
            return true;
        }
        void layers_move()
        {
            session.send_batch([&](auto& batch_buffer)
            {
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    auto target_coor = s.live ? s.allocated_area.coor : hidden_coor;
                    if (s.presented_area.coor(target_coor))
                    {
                        session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd },
                                                      x11::req::configure_window::payload{ .x = (ui32)(si16)target_coor.x,
                                                                                           .y = (ui32)(si16)target_coor.y });
                    }
                }
            });
        }
        void layer_present(text& batch_buffer, layer& s, auto& seq_num_any)
        {
            auto& new_size = s.allocated_area.size;
            auto& new_coor = s.allocated_area.coor;
            auto& old_size = s.presented_area.size;
            auto& old_coor = s.presented_area.coor;
            if (!s.data.data() || new_size.x <= 0 || new_size.y <= 0)
            {
                s.sync.clear();
                return;
            }
            auto target_coor = s.live ? new_coor : hidden_coor;
            auto windowmoved = old_coor(target_coor);
            s.windowsized = s.live && old_size(new_size);
            if (s.windowsized)
            {
                session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.bg_hWnd, },
                                              x11::req::configure_window::payload{ .width  = (ui16)new_size.x,
                                                                                   .height = (ui16)new_size.y });
                s.sync.clear();
                s.sync.push_back(s.allocated_area);
                s.swap_backing();
            }
            else if (windowmoved)
            {
                session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd, },
                                              x11::req::configure_window::payload{ .x = (si16)target_coor.x,
                                                                                   .y = (si16)target_coor.y });
            }
            for (auto r : s.sync)
            {
                r.coor -= new_coor;
                if (r.coor.x < 0 || r.coor.y < 0
                 || r.coor.x + r.size.x > new_size.x
                 || r.coor.y + r.size.y > new_size.y)
                {
                    continue;
                }
                auto dirty_offset = s.shm_offset + r.coor.y * new_size.x * sizeof(ui32);
                seq_num_any = session.accumrq(batch_buffer, x11::req::shm::put_image
                {
                    .major_opcode = session.shm_major_opcode,
                    .drawable     = (ui32)s.fg_hWnd,
                    .gc_id        = (ui32)s.fg_hdc,
                    .total_width  = (ui16)new_size.x,
                    .total_height = (ui16)new_size.y,
                    .src_x        = (ui16)r.coor.x,
                    .src_y        = (ui16)0,        // Use 0, because dirty_offset already points to the required line Y.
                    .src_width    = (ui16)r.size.x, // Dirty rect size.
                    .src_height   = (ui16)r.size.y, //
                    .dst_x        = (si16)r.coor.x, // Window dest coor.
                    .dst_y        = (si16)r.coor.y, //
                    .shm_seg_id   = session.shm_buffer.xid,
                    .offset       = (ui32)dirty_offset, // New data start.
                });
            }
            if (!s.live && windowmoved) // Put transparent pixel to the upper-left corner (the one visible window dot at hidden_coor).
            {
                session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.fg_hWnd,
                                                                    .gc_id       = (ui32)s.fg_hdc });
            }
            if (seq_num_any.has_value())
            {
                session.set_seq_num(seq_num_any.value());
            }
            s.sync.clear();
        }
        void layers_present()
        {
            if (_is_foreground_window()) _or_layers_present();
            else                         _wm_layers_present();
        }
        void _wm_layers_present()
        {
            auto seq_num_any = std::optional<ui16>{};
            session.send_batch([&](auto& batch_buffer)
            {
                for (auto& l : layers)
                {
                    _wm_layer_present(batch_buffer, l, seq_num_any);
                }
            });
            if (seq_num_any.has_value())
            {
                session.sync_reply(seq_num_any.value(), x11::vbi);
            }
        }
        void _or_layers_present()
        {
            auto seq_num_any = std::optional<ui16>{};
            auto window_sized = faux;
            session.send_batch([&](auto& batch_buffer)
            {
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    layer_present(batch_buffer, s, seq_num_any);
                    window_sized |= s.windowsized;
                }
            });
            if (!seq_num_any.has_value()) return; // Return if nothing to sync.
            // Wait for the last window fragment update.
            if (!window_sized)
            {
                session.sync_reply(seq_num_any.value(), x11::vbi);
            }
            else if (window_sized)
            {
                block_mouse_movement.store(true, std::memory_order_release);
                session.sync_reply(seq_num_any.value(), x11::vbi);
                _wait_next_vblank();
                // Make visual swap.
                session.send_batch([&](auto& batch_buffer)
                {
                    for (auto& l : layers)
                    {
                        auto& s = l.get();
                        if (s.windowsized)
                        {
                            s.windowsized = faux;
                            // Hide the layer with prev size.
                            session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.bg_hWnd, },
                                                        x11::req::configure_window::payload{ .x      = (ui16)hidden_coor.x,
                                                                                             .y      = (ui16)hidden_coor.y,
                                                                                             .width  = 1,
                                                                                             .height = 1 });
                            // Reveal the layer with new size.
                            session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd, },
                                                        x11::req::configure_window::payload{ .x = (ui16)s.allocated_area.coor.x,
                                                                                             .y = (ui16)s.allocated_area.coor.y });
                            if (s.fg_hWnd == master.fg_hWnd)
                            {
                                session.set_mouse_input(batch_buffer, master.fg_hWnd, true);
                                session.set_mouse_input(batch_buffer, master.bg_hWnd, faux);
                            }
                            // Put transparent pixel to the upper-left corner (the one visible window dot at hidden_coor).
                            session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.bg_hWnd,
                                                                                .gc_id       = (ui32)s.bg_hdc });
                        }
                    }
                    // Sync accumulated mouse movement.
                    session.accumrq(batch_buffer, x11::req::query_pointer{ .window_id = session.root_window_id }, {},
                    [&](auto& ev, view payload)
                    {
                        if (ev.type != x11::event::Error)
                        {
                            auto m = netxs::start_lifetime_as<x11::req::query_pointer::reply>(payload.data());
                            auto coor = fp2d{ m.root_x, m.root_y };
                            //if (coor == dot_00 || coor == hidden_coor) log(ansi::clr(tint::redlt, "mouse sync at ", coor));
                            //else                                       log("mouse sync at ", coor);
                            _check_if_mouse_moved(coor, true);
                        }
                        block_mouse_movement.store(faux, std::memory_order_release);
                    });
                });
            }
        }
        void layer_timer_start(layer& s, span elapse, ui32 eventid)
        {
            if (!eventid) return;
            layer_timer_stop(s, eventid);
            if (std::find(s.klok.begin(), s.klok.end(), eventid) == s.klok.end())
            {
                s.klok.push_back(eventid);
            }
            timer_threads[eventid] = std::jthread([&, timeout = elapse, eventid](std::stop_token stop_token)
            {
                while (!stop_token.stop_requested())
                {
                    auto lock = std::unique_lock{ timer_mutex }; //todo ???use auto lock = bell::unique_lock();
                    std::condition_variable_any{}.wait_for(lock, stop_token, timeout, [&]{ return stop_token.stop_requested(); });
                    if (stop_token.stop_requested()) break;
                    timer_event(eventid);
                }
            });
        }
        void layer_timer_stop(layer& s, ui32 eventid)
        {
            auto iter = std::find(s.klok.begin(), s.klok.end(), eventid);
            if (iter != s.klok.end())
            {
                s.klok.erase(iter);
            }
            auto it = timer_threads.find(eventid);
            if (it != timer_threads.end())
            {
                timer_threads.erase(it); // jthread dtor auto calls request_stop() and join.
            }
        }
        void layer_sync_bits(layer& s, rect area, bool zeroize = faux)
        {
            if (area)
            {
                s.allocated_area.coor = area.coor;
                if (s.allocated_area.size(area.size))
                {
                    auto required_pixels = std::max(1u, (ui32)(s.allocated_area.size.x * s.allocated_area.size.y));
                    if (required_pixels > s.shm_pixel_limit) // Recalc new shm buffer limits.
                    {
                        auto ratio = (fp32)session.shm_buffer.len / s.shm_pixel_limit; // inc div by 4
                        auto new_shm_buffer_len = (ui32)std::ceil(ratio * required_pixels * 1.1f); // inc mul by 4  // 1.1f: +~10%
                        auto shm_buffer = x11::session_t::shm_buffer_t{};
                        if (shm_buffer.allocate(new_shm_buffer_len))
                        {
                            auto prev_buffer = session.shm_attach(shm_buffer);
                            auto prev_images = _recalc_layer_offsets();
                            auto i = 0;
                            for (auto prev_data : prev_images) // Copy existing bitmaps from the prev_buffer to the new buffer.
                            {
                                auto& l = layers[i++].get();
                                auto dst = shm_buffer.ptr + l.shm_offset;
                                std::memcpy(dst, prev_data.data(), prev_data.length() * sizeof(argb));
                                // Switch to the new buffer.
                                auto bitmap_span = std::span<argb>{ (argb*)dst, prev_data.length() };
                                l.data = bits{ bitmap_span, prev_data.area() };
                            }
                            session.shm_detach(prev_buffer);
                            // Deferred deallocation in sync with X-server.
                            session.sendrq(x11::req::get_input_focus{}, {}, [prev_buffer](auto& /*ev*/, view /*payload*/) mutable
                            {
                                prev_buffer.deallocate();
                                if constexpr (debugmode) log("prev shm_buffer deallocated");
                            });
                        }
                        else
                        {
                            log(ansi::err("%%Failed to allocate MIT-SHM buffer of %% bytes", prompt::x11, new_shm_buffer_len));
                        }
                    }
                    auto bitmap_span = std::span<argb>{ (argb*)(session.shm_buffer.ptr + s.shm_offset), required_pixels };
                    s.data = bits{ bitmap_span, s.allocated_area };
                    zeroize = true;
                }
                if (zeroize) s.wipe();
            }
            s.data.move(s.allocated_area.coor);
        }
        //todo this doesn't work in wslg
        //void layer_opacity(ui32 window_id, fp64 alpha)
        //{
        //    alpha = std::clamp(alpha, 0.0, 1.0);
        //    auto opacity_value = (ui32)(alpha * 4294967295.0);
        //    session.sendrq(x11::req::change_property{ .window_id = window_id,
        //                                              .property  = session.atom_net_wm_window_opacity,
        //                                              .type      = session.atom_cardinal },
        //                                            opacity_value);
        //    if constexpr (debugmode) log("%% Window 0x%% opacity set to %%", prompt::x11, utf::to_hex(window_id), alpha);
        //}
        void window_sync_taskbar(si32 new_state)
        {
            if (new_state == winstate::minimized)
            {
                netxs::set_flag<task::moved>(reload); // Trigger to hide (case without wm).
                // Drop input focus (request to minimize to taskbar).
                session.sendrq(x11::req::send_event{ .destination_id = session.root_window_id,
                                                     .event_mask     = 0x00180000, // SubstructureNotifyMask | SubstructureRedirectMask
                                                     .event_type     = x11::event::ClientMessage,
                                                     .originator_id  = (ui32)master.wm_hWnd,
                                                     .message_type   = session.atom_wm_change_state,
                                                     .serial         = 3u }); // 3: IconicState
            }
            else
            {
                //todo ?should we restore itself?
            }
        }
        rect window_get_fs_area(rect /*window_area*/)
        {
            //todo multi-monitor setup
            return rect{ dot_00, session.x11_display_size };
        }
        bool window_post_message(arch target_id, si32 command, view block)
        {
            if constexpr (debug_foci) if (command == ipc::main_focus)
            {
                auto target_list = std::span<ui32>{ (ui32*)block.data(), block.size() / sizeof(ui32) };
                auto s = utf::fprint("sending focus_group to id=%%:\n", utf::to_hex_0x(target_id));
                for (auto t : target_list) s += "  " + utf::to_hex_0x(t) + (t == master.hWnd ? " <- this\n" : "\n");
                log<faux>(s);
            }
            return _post_message(target_id, command, block, noop{});
        }
        void window_post_command(arch target_id, si32 command, arch lParam = {})
        {
            if constexpr (debugmode) log("window_post_command: target_id=%% command=%% (%%)", utf::to_hex_0x(target_id), ipc::str(command), command);
            _post_command(target_id, command, lParam);
        }
        cont window_recv_command(arch lParam)
        {
            auto& received_data = recv_buffers[lParam].received_data;
            auto command = netxs::start_lifetime_as<si32>(received_data.data());
            auto crop = cont{ .cmd = command, .ptr = received_data.data() + sizeof(si32), .len = (ui32)(received_data.size() - sizeof(si32)) };
            return crop;
        }
        void _window_make_exposed()
        {
            session.send_batch([&](auto& batch_buffer)
            {
                if constexpr (debugmode) log("Make window exposed (request to set ontop): master.hWnd=%%", utf::to_hex_0x(master.hWnd));
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd },
                                x11::req::configure_window::payload{ .stack_mode = x11::req::configure_window::Above });
                }
            });
        }
        void window_make_foreground(ui32 target_id)
        {
            if constexpr (debug_foci) log("  window_make_foreground(focus+expose): dest=%%", utf::to_hex_0x(target_id));
            _set_focus(target_id);
            window_post_command(target_id, ipc::expose_win);
        }
        ui32 window_get_focused()
        {
            auto focused_window_id = session.sync_get_input_focus();
            return focused_window_id;
        }
        void window_make_focused_impl()
        {
            //window_make_foreground((ui32)master.hWnd);
            //_set_focus((ui32)master.wm_hWnd);
            //todo
            //if constexpr (debugmode)
            //{
            //    log("Try to set input focus");
            //    session.sendrq(x11::req::set_input_focus{ .window_id = (ui32)master.wm_hWnd, .time = last_x11_timestamp }, {}, [&](auto& ev, view /*payload*/)
            //    {
            //        if (ev.type == x11::event::Error)
            //        {
            //            log("Failed to set focus");
            //        }
            //    });
            //}
            //else
            //{
            //    session.sendrq(x11::req::set_input_focus{ .window_id = (ui32)master.wm_hWnd, .time = last_x11_timestamp });
            //}
        }
        void window_make_exposed()
        {
            _window_make_exposed();
        }
        void window_make_topmost(bool state)
        {
            ontop_state = state;
            if (!_check_foreground_state() && !state && _is_foreground_window()) // Trigger system-wide z-reordering if AlwaysOnTop is off.
            {
                session.send_batch([&](auto& batch_buffer)
                {
                    _trigger_to_update_alwaysontop(batch_buffer, master);
                });
            }
        }
        void _update_hidden_layers_size_and_position()
        {
            session.send_batch([&](auto& batch_buffer)
            {
                auto is_background_window = !_is_foreground_window();
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.bg_hWnd, },
                                                x11::req::configure_window::payload{ .x = (ui16)hidden_coor.x,
                                                                                     .y = (ui16)hidden_coor.y });
                    if (!s.live || is_background_window)
                    {
                        session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd, },
                                                    x11::req::configure_window::payload{ .x = (ui16)hidden_coor.x,
                                                                                         .y = (ui16)hidden_coor.y });
                    }
                }
            });
        }
        void _reply_command(ui32 originator_id, ui32 serial, ui32 result)
        {
            if (!originator_id) return;
            //if constexpr (debugmode) log("_reply_command: seq=%%", session.sync_sequence_counter + (ui16)1);
            session.syncrq(x11::req::send_event{ .destination_id = originator_id,
                                                 .event_type     = x11::event::ClientMessage,
                                                 .originator_id  = 0,
                                                 .message_type   = session.atom_vtmx,
                                                 .serial         = serial,
                                                 .command        = (ui32)ipc::send_reply,
                                                 .lParam         = result });
        }
        void _close_command(ui32 originator_id)
        {
            if (!originator_id) return;
            if constexpr (debugmode) log("_close_command: seq=%%", session.sync_sequence_counter + (ui16)1);
            session.sendrq(x11::req::send_event{ .destination_id = originator_id,
                                                 .event_type     = x11::event::ClientMessage,
                                                 .originator_id  = 0,
                                                 .message_type   = session.atom_wm_protocols,
                                                 .serial         = session.atom_wm_delete_window });
        }
        void window_message_pump()
        {
            if constexpr (debugmode) log("window_message_pump started");
            auto wm_seq_num_any = std::optional<ui16>{};
            auto read_buffer = text(256, '\0'); // 256: Avoid SSO.
            read_buffer.resize(x11::recv_packet_size); // Classic read_buffer size.
            while (session.x11connection->recv_all(read_buffer.data(), read_buffer.size()).size() == x11::recv_packet_size)
            {
                assert(read_buffer.size() == x11::recv_packet_size);
                auto ev = netxs::start_lifetime_as<x11::event::any>(read_buffer.data());
                auto type = ev.type & 0x7F;
                auto synthetic = !!(ev.type & 0x80);
                if constexpr (debugmode) if (type != x11::event::GenericEvent && type != session.shm_completion_event)
                {
                    //log("%%seq=%% event=%% (%%)", prompt::x11, ev.sequence, session.event_str(type), type);
                }
                //if constexpr (debugmode)
                //{
                //    if (session.received_replies[ev.sequence].load(std::memory_order_acquire))
                //    {
                //        log("%%Frame rendering is complete", prompt::x11);
                //    }
                //}
                session.received_replies[ev.sequence].store(faux, std::memory_order_release);
                if (type == x11::event::Error)
                {
                    session.parse_error(ev, read_buffer);
                    read_buffer.resize(x11::recv_packet_size); // Restore classic read_buffer size.
                    continue;
                }
                else if (type == x11::event::Reply)
                {
                    session.parse_reply(ev, read_buffer);
                    read_buffer.resize(x11::recv_packet_size); // Restore classic read_buffer size.
                }
                //else if (type == x11::event::CreateNotify)
                //{
                //    if constexpr (debugmode) log("Window created");
                //    break;
                //}
                else if (type == x11::event::MapNotify)
                {
                    auto mn = netxs::start_lifetime_as<x11::event::map_notify>(read_buffer.data());
                    if constexpr (debugmode) log("Window mapped event_window_id=0x%% window_id=0x%% override=%%", utf::to_hex(mn.event_window_id), utf::to_hex(mn.window_id), (si32)mn.override);
                }
                else if (type == x11::event::UnmapNotify)
                {
                    auto mn = netxs::start_lifetime_as<x11::event::unmap_notify>(read_buffer.data());
                    if constexpr (debugmode) log("Window unmapped event_window_id=0x%% window_id=0x%% from_configure=%%", utf::to_hex(mn.event_window_id), utf::to_hex(mn.window_id), (si32)mn.from_configure);
                    if (mn.window_id == master.wm_hWnd)
                    {
                        if constexpr (debugmode) log(ansi::err("winstate::minimized"));
                        auto lock_ui = bell::sync();
                        prev_window_state = fsmode != winstate::minimized ? fsmode : winstate::normal;
                        set_state(winstate::minimized, true);
                        netxs::set_flag<task::moved>(reload); // Trigger to hide.
                    }
                }
                else if (type == x11::event::Expose)
                {
                    auto ex = netxs::start_lifetime_as<x11::event::expose_event>(read_buffer.data());
                    auto dirty_region = rect{{ ex.x, ex.y }, { ex.width, ex.height }};
                    //if constexpr (debugmode) log("Expose event: window_id=0x%% region=%% left_count=%% is_foreground_window=%%", utf::to_hex(ex.window_id), dirty_region, ex.count, _is_foreground_window());
                    if (!_is_foreground_window())
                    for (auto& l : layers)
                    {
                        auto& s = l.get();
                        if (s.wm_hWnd == ex.window_id)
                        {
                            if (dirty_region.size == dot_11)
                            {
                                // Put transparent pixel to the upper-left corner.
                                session.sendrq(x11::req::poly_point{ .drawable_id = (ui32)s.wm_hWnd,
                                                                     .gc_id       = (ui32)s.wm_hdc });
                            }
                            else if (s.live && ex.count == 0)
                            {
                                auto lock_ui = bell::sync();
                                if (s.unfocused_area.size > dot_11)
                                {
                                    auto visible_area = s.unfocused_area;
                                    //todo update dirty_region only
                                    // auto visible_area = ...;
                                    auto seq_num_any = std::optional<ui16>{};
                                    session.send_batch([&](auto& batch_buffer) // Render the entire window raster.
                                    {
                                        _blit_wm_layer(batch_buffer, s, visible_area, seq_num_any);
                                    });
                                    if (seq_num_any.has_value())
                                    {
                                        session.sync_reply(seq_num_any.value(), x11::vbi);
                                    }
                                }
                            }
                            break;
                        }
                    }
                    continue;
                }
                else if (type == x11::event::ConfigureNotify) // WM_WINDOWPOSCHANGED
                {
                    auto cn = netxs::start_lifetime_as<x11::event::configure_notify>(read_buffer.data());
                    auto new_area = rect{{ cn.x, cn.y }, { cn.width, cn.height }};
                    //if constexpr (debugmode) log("Window reconfigured: window_id=%% event_window_id=%% area=%% or=%% synth=%%", utf::to_hex(cn.window_id), utf::to_hex(cn.event_window_id), new_area, (si32)cn.override_redirect, (si32)synthetic);
                    if (cn.window_id == session.root_window_id)
                    {
                        if (session.x11_display_size != new_area.size)
                        {
                            base::enqueue([&, new_area](auto& /*boss*/)
                            {
                                session.set_x11_display_size(new_area.size);
                                hidden_coor = session.x11_display_size - dot_11;
                                if (fsmode == winstate::maximized) set_state(winstate::normal);
                                if (!master.effective_area.trim(rect{ dot_00, hidden_coor })) // Move window to the display center if out.
                                {
                                    auto delta = hidden_coor / 2 - (master.effective_area.coor + master.effective_area.size / 2);
                                    move_window(delta);
                                }
                                _update_hidden_layers_size_and_position();
                                //sync_pixel_layout(); // Align grips and shadow.
                                netxs::set_flag<task::all>(reload); // Refill all layers to trigger WM rescaling.
                                update_gui();
                            });
                            if constexpr (debugmode) log("    Root window reconfigured: area=%%", new_area);
                        }
                    }
                    else // Update wm-layers.
                    {
                        for (auto& l : layers)
                        {
                            auto& s = l.get();
                            if (cn.window_id == s.wm_hWnd)
                            {
                                auto lock_ui = bell::sync();
                                auto visible_coor = s.allocated_area.trim(_session_workarea()).coor;
                                if (!synthetic/*case without reparenting*/ && new_area.coor != visible_coor && new_area.coor == dot_00) // Filter fake notifications (on pure X11).
                                {
                                    break;
                                }
                                auto resized = new_area.size != s.unfocused_area.size;
                                s.unfocused_area = new_area;
                                if (resized)
                                {
                                    session.send_batch([&](auto& batch_buffer) // Render the entire window raster.
                                    {
                                        if (_is_foreground_window() || new_area.size == dot_11) // Draw transparent dot.
                                        {
                                            if (s.wm_hWnd == master.wm_hWnd && s.mouse_input_state == true) // Make the master.wm_hWnd invisible for mouse.
                                            {
                                                s.mouse_input_state = faux;
                                                session.set_mouse_input(batch_buffer, master.wm_hWnd, faux);
                                            }
                                            // Put transparent pixel to the upper-left corner.
                                            session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.wm_hWnd,
                                                                                                .gc_id       = (ui32)s.wm_hdc });
                                        }
                                        else // if (!_is_foreground_window()) // Render the entire wm-layer.
                                        {
                                            if (s.wm_hWnd == master.wm_hWnd && s.mouse_input_state == faux) // Make the master.wm_hWnd visible for mouse.
                                            {
                                                s.mouse_input_state = true;
                                                session.set_mouse_input(batch_buffer, master.wm_hWnd, true);
                                            }
                                            _blit_wm_layer(batch_buffer, s, new_area, wm_seq_num_any);
                                        }
                                    });
                                    if (wm_resized_count == 1 && !_is_foreground_window()) // Wait the last resized layer and hide all fg-layers.
                                    {
                                        //log("_hide_fg_layers: wm_resized_count == 1");
                                        if (wm_seq_num_any.has_value())
                                        {
                                            session.sync_reply(wm_seq_num_any.value(), x11::vbi);
                                            wm_seq_num_any = {};
                                            _wait_next_vblank();
                                        }
                                        _hide_fg_layers();
                                    }
                                    --wm_resized_count;
                                    //log("ConfigureNotify: --wm_resized_count=%% new_area=%% s.id=0x%%", wm_resized_count, new_area, utf::to_hex(cn.window_id));
                                }
                                break;
                            }
                        }
                    }
                }
                else if (type == x11::event::ClientMessage)
                {
                    auto msg = netxs::start_lifetime_as<x11::req::send_event::reply>(read_buffer.data());
                    auto originator_id = msg.originator_id;
                    if (auto iter = recv_buffers.find(originator_id); iter != recv_buffers.end() && iter->second.received_data.size()) // Append existing buffer.
                    {
                        auto& peer = iter->second;
                        auto data_length = peer.received_data.size();
                        auto rest = data_length - peer.received_bytes;
                        auto step = std::min((size_t)6 * 4, rest);
                        auto src = (char*)&msg.message_type; // Start from chunk.data32[0].
                        auto dst = peer.received_data.data() + peer.received_bytes;
                        std::memcpy(dst, src, step);
                        peer.received_bytes += step;
                        //if constexpr (debugmode) log("WIN32_WM_USER: Append existing buffer from originator_id=0x%% recvd=%% rest=%% total=%%", utf::to_hex(originator_id), peer.received_bytes, peer.received_data.size() - peer.received_bytes, peer.received_data.size());
                        if (peer.received_bytes == data_length) // Done.
                        {
                            auto result = run_command(ipc::cmd_w_data, originator_id);
                            _reply_command(originator_id, peer.serial, result);
                            peer.received_bytes = 0;
                            peer.received_data.clear();
                        }
                    }
                    else if (msg.message_type == session.atom_vtmx && msg.format == 32) // WIN32_WM_USER
                    {
                        auto command = (arch)msg.command;
                        auto lParam  = (arch)msg.lParam;
                        if constexpr (debugmode) log("%%WIN32_WM_USER cmd=%% (%%) lParam=%%", prompt::x11, ipc::str(command), command, utf::to_hex_0x(lParam));
                        if (command == ipc::cmd_w_data) // msg.lParam contains data length when command == ipc::cmd_w_data.
                        {
                            auto data_length = (size_t)lParam;
                            auto& peer = recv_buffers[originator_id];
                            peer.received_data.resize(data_length);
                            auto dst = peer.received_data.data();
                            auto src = (char*)&msg.data32[0]; // x11::req::send_event::reply::data32[0] contains real command id.
                            auto step = std::min((size_t)4 * 2/*first packet payload*/, data_length);
                            std::memcpy(dst, src, step);
                            peer.received_bytes = step;
                            peer.serial = msg.serial;
                            if (data_length == peer.received_bytes) // Single packet.
                            {
                                auto result = run_command(command, originator_id);
                                peer.received_bytes = 0;
                                peer.received_data.clear();
                                if (peer.received_data.capacity() > 4096)
                                {
                                    peer.received_data.shrink_to_fit();
                                }
                                _reply_command(originator_id, msg.serial, result);
                            }
                        }
                        else if (command != ipc::send_reply)
                        {
                            auto result = run_command(command, lParam);
                            _reply_command(originator_id, msg.serial, result);
                        }
                    }
                    else if (msg.message_type == session.atom_wm_protocols
                          && msg.serial       == session.atom_wm_delete_window)
                    {
                        // - User somehow closes window via window manager.
                        // - window_shutdown().
                        // Just interrupt the event loop.
                        goto break_break;
                    }
                }
                else if (type == x11::event::PropertyNotify) // Tracking global refocus and remote clipboard INCR.
                {
                    auto e = netxs::start_lifetime_as<x11::event::property_notify>(read_buffer.data());
                    if constexpr (faux && debugmode)
                    {
                        if (e.window_id == session.sync_msg_window_id) // To avoid deadlock on session.sync_mutex in get_atom_name().
                        {
                            log("%%PropertyNotify atom=%% e.state='%%'(%%) e.window_id=%%", prompt::x11, e.atom, e.state ? "DELETED" : "NEW VALUE", (si32)e.state, utf::to_hex_0x(e.window_id));
                        }
                        else
                        {
                            log("%%PropertyNotify atom=%% (%%) e.state='%%'(%%) e.window_id=%%", prompt::x11, e.atom, session.get_atom_name(e.atom), e.state ? "DELETED" : "NEW VALUE", (si32)e.state, utf::to_hex_0x(e.window_id));
                        }
                    }
                    if (e.window_id == session.root_window_id)
                    {
                        if (ontop_state && _is_foreground_window() && e.atom == session.atom_vtm_always_on_top) // Update OnTop z-order if AlwaysOnTop enabled.
                        {
                            if constexpr (debugmode) log(ansi::clr(tint::greenlt, utf::fprint("  Try to set OnTop z-order")));
                            session.sendrq<x11::req::get_property>({ .window_id   = session.root_window_id,
                                                                     .property    = session.atom_vtm_always_on_top,
                                                                     .prop_type   = session.atom_window,
                                                                     .long_length = 1 }, {},
                            [&](auto& ev, view payload)
                            {
                                if (ev.type == x11::event::Error)
                                {
                                    if constexpr (debugmode) log("get_property error");
                                    return;
                                }
                                payload.remove_prefix(sizeof(ev));
                                auto reply = netxs::start_lifetime_as<x11::req::get_property::reply>(ev);
                                if (reply.format == sizeof(ui32) * 8 && reply.prop_type == session.atom_window && reply.value_len > 0 && payload.size() >= 4)
                                {
                                    auto ontop_window_id = netxs::start_lifetime_as<ui32>(payload.data());
                                    if (ontop_window_id != master.wm_hWnd) // Do nothing if our window triggers the event.
                                    {
                                        auto lock_ui = bell::sync();
                                        _window_make_exposed();
                                    }
                                }
                            });
                        }
                        if (e.atom == session.atom_net_active_window && session.wl_present) // Workaround: Xwayland doesn't report focus events (to our main window) when clicking on taskbar. The focus is returned to the wrong layer from which it was taken. Setting the WM_TRANSIENT_FOR property makes no difference.
                        {
                            session.sendrq<x11::req::get_property>({ .window_id   = session.root_window_id,
                                                                     .property    = session.atom_net_active_window,
                                                                     .prop_type   = session.atom_window,
                                                                     .long_length = 1 }, {},
                            [&](auto& ev, view payload)
                            {
                                if (ev.type == x11::event::Error)
                                {
                                    if constexpr (debugmode) log("get_property error");
                                    return;
                                }
                                payload.remove_prefix(sizeof(ev));
                                auto reply = netxs::start_lifetime_as<x11::req::get_property::reply>(ev);
                                if (reply.format == sizeof(ui32) * 8 && reply.prop_type == session.atom_window && reply.value_len > 0 && payload.size() >= 4)
                                {
                                    auto active_window = netxs::start_lifetime_as<ui32>(payload.data());
                                    if constexpr (debugmode) log("%%  Got reply: refocus: active_window=0x%% seq=%%", prompt::x11, utf::to_hex(active_window), reply.sequence);
                                    auto our_resource_id = session.is_our_resource_id(active_window);
                                    auto os_focused = mfocus.is_os_focused();
                                    auto focus_changed = os_focused == !our_resource_id;
                                    if (focus_changed)
                                    {
                                        auto focused = !!our_resource_id;
                                        if constexpr (debugmode) log(ansi::clr(tint::greenlt, utf::fprint("  Focus changed: focused=%%", focused)));
                                        if (focused && active_window != master.fg_hWnd
                                                    && active_window != master.bg_hWnd
                                                    && active_window != master.wm_hWnd) // Forward the input focus to our main window.
                                        {
                                            session.sendrq(x11::req::set_input_focus{ .window_id = (ui32)master.wm_hWnd });
                                        }
                                    }
                                }
                            });
                        }
                        else if (session.atom_net_workarea && e.atom == session.atom_net_workarea)
                        {
                            if constexpr (debugmode) log("Request atom_net_workarea value");
                            session.sendrq<x11::req::get_property>({ .window_id   = session.root_window_id,
                                                                     .property    = session.atom_net_workarea,
                                                                     .prop_type   = session.atom_cardinal,
                                                                     .long_length = 4 }, {},
                            [&](auto& ev, view payload)
                            {
                                if (ev.type == x11::event::Error)
                                {
                                    if constexpr (debugmode) log("get_property atom_net_workarea error");
                                }
                                else
                                {
                                    payload.remove_prefix(sizeof(ev));
                                    if constexpr (debugmode) log("Recieved reply for atom_net_workarea value");
                                    auto reply = netxs::start_lifetime_as<x11::req::get_property::reply>(ev);
                                    if (reply.format == sizeof(ui32) * 8 && reply.prop_type == session.atom_cardinal && payload.size() >= 16)
                                    {
                                        //todo unify
                                        auto ptr = (ui32 const*)(payload.data());
                                        auto x = netxs::start_lifetime_as<si32>(ptr + 0);
                                        auto y = netxs::start_lifetime_as<si32>(ptr + 1);
                                        auto w = netxs::start_lifetime_as<si32>(ptr + 2);
                                        auto h = netxs::start_lifetime_as<si32>(ptr + 3);
                                        session.workarea = rect{{ x, y }, { w, h }};
                                        if constexpr (debugmode) log("%%Received property for atom='_NET_WORKAREA' value=", prompt::x11, session.workarea);
                                    }
                                }
                            });
                        }
                        else if (e.atom == session.atom_xkb_rules_names) // The list of keyboard layouts has changed.
                        {
                            _keybd_load_layouts();
                        }
                    }
                    if (incr_transfer.size())
                    {
                        auto iter = std::find_if(incr_transfer.begin(), incr_transfer.end(), [&](auto& peer)
                        {
                            if constexpr (debugmode) log("find_if: peer.requester_id=%%", utf::to_hex_0x(peer.requester_id));
                            return e.window_id == peer.requester_id
                                && e.atom      == peer.property_id
                                && e.state     == 1/*deleted*/;
                        });
                        if (iter == incr_transfer.end())
                        {
                            if constexpr (debugmode) log(ansi::clr(greenlt, utf::fprint(" No peers found: ")));
                        }
                        else
                        {
                            auto chunk_size = session.max_chunk_bytes();
                            auto& transfer = *iter;
                            auto remains = transfer.data.size() - transfer.current_pos;
                            if constexpr (debugmode) log(ansi::clr(greenlt, utf::fprint(" INCR transfer: remains=%%", remains)));
                            if (remains > 0)
                            {
                                auto send_now = std::min(chunk_size, remains);
                                auto chunk_view = view{ &transfer.data[transfer.current_pos], send_now };
                                session.send_batch([&](auto& batch_buffer)
                                {
                                    session.accumrq(batch_buffer, x11::req::change_property{ .window_id = transfer.requester_id,
                                                                                             .property  = transfer.property_id,
                                                                                             .type      = transfer.target_id,
                                                                                             .format    = 8 },
                                                                                        chunk_view);
                                });
                                transfer.current_pos += send_now;
                            }
                            else // Finalize transfer.
                            {
                                session.send_batch([&](auto& batch_buffer)
                                {
                                    session.accumrq(batch_buffer, x11::req::change_window_attrs{ .window_id = transfer.requester_id }, // Stop tracking property delete on remote window.
                                        x11::req::change_window_attrs::payload{ .event_mask = 0 });
                                    session.accumrq(batch_buffer, x11::req::change_property{ .window_id = transfer.requester_id,
                                                                                             .property  = transfer.property_id,
                                                                                             .type      = transfer.target_id,
                                                                                             .format    = 8 },
                                                                                        view{});
                                });
                                incr_transfer.erase(iter);
                            }
                        }
                    }
                    continue; // Skip sys_command(syscmd::update).
                }
                else if (type == x11::event::GenericEvent)
                {
                    if (ev.detail == session.xi2_major_opcode) // XInput2.
                    {
                        auto tail_size = ev.length * 4;
                        read_buffer.resize(x11::recv_packet_size + tail_size); // Read a whole XI2 packet.
                        if (session.x11connection->recv_all(read_buffer.data() + x11::recv_packet_size, tail_size).size() == tail_size)
                        {
                            if (!input_read(read_buffer))
                            {
                                goto break_break;
                            }
                        }
                        read_buffer.resize(x11::recv_packet_size); // Restore classic read_buffer size.
                    }
                    else if (ev.detail == session.xpresent_major_opcode) // XPresent.
                    {
                        auto tail_size = ev.length * 4;
                        read_buffer.resize(x11::recv_packet_size + tail_size); // Read a whole XI2 packet.
                        if (session.x11connection->recv_all(read_buffer.data() + x11::recv_packet_size, tail_size).size() == tail_size)
                        {
                            auto be = netxs::start_lifetime_as<x11::req::xpresent::base>(read_buffer.data());
                            //if constexpr (debugmode) log(ansi::hi("XPresent Notify evtype=%% length=%%"), be.evtype, be.length);
                            if (be.evtype == x11::req::xpresent::ConfigureNotify)
                            {
                                auto cf = netxs::start_lifetime_as<x11::req::xpresent::configure_notify>(read_buffer.data());
                                if constexpr (debugmode) log(ansi::hi("PresentConfigureNotify:"),
                                    "\n\t event_id      = 0x", utf::to_hex(cf.event_id),
                                    "\n\t window_id     = 0x", utf::to_hex(cf.window_id),
                                    "\n\t x             = ", cf.x,
                                    "\n\t y             = ", cf.y,
                                    "\n\t width         = ", cf.width,
                                    "\n\t height        = ", cf.height,
                                    "\n\t off_x         = ", cf.off_x,
                                    "\n\t off_y         = ", cf.off_y,
                                    "\n\t pixmap_width  = ", cf.pixmap_width,
                                    "\n\t pixmap_height = ", cf.pixmap_height,
                                    "\n\t pixmap_flags  = ", cf.pixmap_flags);
                            }
                            else if (be.evtype == x11::req::xpresent::CompleteNotify)
                            {
                                auto cm = netxs::start_lifetime_as<x11::req::xpresent::complete_notify>(read_buffer.data());
                                //if constexpr (debugmode) log(ansi::hi("PresentCompleteNotify:"),
                                //    "\n\t serial    = ",   (ui32)cm.serial,
                                //    "\n\t kind      = ",   (ui32)cm.kind,
                                //    "\n\t mode      = ",   (ui32)cm.mode,
                                //    "\n\t event_id  = 0x", utf::to_hex(cm.event_id),
                                //    "\n\t window_id = 0x", utf::to_hex(cm.window_id),
                                //    "\n\t ust       = ",   cm.ust,
                                //    "\n\t msc       = ",   cm.msc);
                                current_msc = cm.msc;
                                session.received_replies[cm.serial & 0xFFFF].store(faux, std::memory_order_release);
                            }
                            else if (be.evtype == x11::req::xpresent::IdleNotify)
                            {
                                auto in = netxs::start_lifetime_as<x11::req::xpresent::idle_notify>(read_buffer.data());
                                if constexpr (debugmode) log(ansi::hi("PresentIdleNotify:"),
                                    "\n\t event_id     = 0x", utf::to_hex(in.event_id),
                                    "\n\t window_id    = 0x", utf::to_hex(in.window_id),
                                    "\n\t serial       = ",   (ui32)in.serial,
                                    "\n\t pixmap_id    = 0x", utf::to_hex(in.pixmap_id),
                                    "\n\t idle_fence   = 0x", utf::to_hex(in.idle_fence));
                                //session.received_replies[in.serial & 0xFFFF].store(faux, std::memory_order_release);
                            }
                        }
                        read_buffer.resize(x11::recv_packet_size); // Restore classic read_buffer size.
                    }
                }
                else if (type == x11::event::SelectionClear)
                {
                    // Clipboard is invalidated (someone takes ownership).
                    we_clipboard_owner = faux;
                    if constexpr (debugmode) log(ansi::clr(greenlt, "someone takes clipboard ownership"));
                }
                else if (type == x11::event::SelectionRequest)
                {
                    auto sr = netxs::start_lifetime_as<x11::event::selection_request>(read_buffer.data());
                    if (!we_clipboard_owner)
                    {
                        if constexpr (debugmode) log(ansi::clr(greenlt, "unexpected clipboard request"));
                        session.sendrq(x11::req::send_event{ .destination_id = sr.requester_window_id,
                                                             .event_type     = x11::event::SelectionNotify, // SelectionNotify:
                                                             .originator_id  = sr.time,                     // - time
                                                             .message_type   = sr.requester_window_id,      // - requester
                                                             .serial         = sr.selection_id,             // - selection
                                                             .command        = sr.target_id,                // - target
                                                             .lParam         = 0 });                        // - property  0: None
                        continue;
                    }
                    auto [clipdata_form, clipdata_utf8] = [&] // Make a safe copy.
                    {
                        auto lock = bell::sync();
                        auto clipdata_lock = stream.s11n::clipdata.freeze();
                        return sr.target_id == session.atom_targets ? std::pair{ clipdata_lock.thing.form, text{} }
                                                                    : std::pair{ clipdata_lock.thing.form, clipdata_lock.thing.utf8 };
                    }();
                    session.send_batch([&](auto& batch_buffer)
                    {
                        auto destination_id = sr.requester_window_id;
                        if (sr.target_id == session.atom_targets) // Supported clipboard formats requested (TARGETS, UTF8_STRING).
                        {
                            if constexpr (debugmode) log(ansi::clr(greenlt, "clipboard formats requested"));
                            auto targets = std::vector({ session.atom_targets,
                                                           session.atom_utf8_string,
                                                           session.atom_string,
                                                           session.atom_text,               // "TEXT" in current LC encoding. We support UTF-8 only.
                                                           session.atom_text_plain,         // "text/plain"
                                                           session.atom_text_plain_utf8 }); // "text/plain;charset=utf-8"
                            if (clipdata_form == mime::ansitext
                             || clipdata_form == mime::htmltext
                             || clipdata_form == mime::richtext)
                            {
                                targets.push_back(session.atom_text_ansivt);   // "text/ansivt"
                                targets.push_back(session.atom_text_html);     // "text/html"
                                targets.push_back(session.atom_text_richtext); // "text/richtext"
                            }
                            session.accumrq(batch_buffer, x11::req::change_property{ .window_id = sr.requester_window_id,
                                                                                     .property  = sr.property_id,
                                                                                     .type      = session.atom_atom },
                                                                                    targets);
                        }
                        else if (sr.target_id == session.atom_multiple) // Send multiple clipboard data forms.
                        {
                            //todo
                            if constexpr (debugmode) log(ansi::err("not implemented: Requested multiple clipboard data forms"));
                            sr.target_id = 0;
                        }
                        else
                        {
                            // Make a copy under the session.mutex (session.send_batch).
                            if (sr.target_id == session.atom_text_html)// || (sr.target_id == session.atom_text_ansivt && clipdata_form == mime::htmltext)) // Gen HTML.
                            {
                                auto post = page{ clipdata_utf8 };
                                auto [html, code] = post.to_html();
                                clipdata_utf8 = std::move(code);
                            }
                            else if (sr.target_id == session.atom_text_richtext)// || (sr.target_id == session.atom_text_ansivt && clipdata_form == mime::richtext)) // Gen RTF.
                            {
                                auto post = page{ clipdata_utf8 };
                                clipdata_utf8 = post.to_rich();
                            }
                            else if (sr.target_id == session.atom_utf8_string // Copy plain text data.
                                  || sr.target_id == session.atom_string
                                  || sr.target_id == session.atom_text
                                  || sr.target_id == session.atom_text_plain
                                  || sr.target_id == session.atom_text_plain_utf8)
                            {
                                if (clipdata_form == mime::richtext
                                 || clipdata_form == mime::htmltext) // Convert to plain text.
                                {
                                    auto post = page{ clipdata_utf8 };
                                    clipdata_utf8 = post.to_utf8<faux>();
                                }
                            }
                            if constexpr (debugmode) log(ansi::clr(greenlt, utf::fprint("clipboard data requested by %%. data size=%%", utf::to_hex_0x(sr.requester_window_id), clipdata_utf8.size())));
                            if (sr.target_id == session.atom_text_ansivt && clipdata_utf8.size()) // Mark our format.
                            {
                                clipdata_utf8.push_back((byte)clipdata_form);
                            }
                            if (clipdata_utf8.size() <= session.max_chunk_bytes()) // Send directly.
                            {
                                if constexpr (debugmode) log(ansi::clr(greenlt, utf::fprint("  send clipdata directly (%% bytes): '%%...'", clipdata_utf8.size(), utf::debase437(clipdata_utf8).substr(0, std::min(clipdata_utf8.size(), (size_t)20)))));
                                session.accumrq(batch_buffer, x11::req::change_property{ .window_id = sr.requester_window_id,
                                                                                         .property  = sr.property_id,
                                                                                         .type      = sr.target_id,
                                                                                         .format    = 8 }, // 8-bit text.
                                                                                        clipdata_utf8);
                            }
                            else // Activate INCR.
                            {
                                if constexpr (debugmode) log(ansi::clr(greenlt, utf::fprint("  activate INCR with peer=%%", utf::to_hex_0x(sr.requester_window_id))));
                                auto iter = std::find_if(incr_transfer.begin(), incr_transfer.end(), [&](auto& peer)
                                {
                                    return peer.requester_id == sr.requester_window_id
                                        && peer.property_id  == sr.property_id;
                                });
                                //if (iter != incr_transfer.end()) // Abort incomplete transfer.
                                //{
                                //    session.accumrq(batch_buffer, x11::req::send_event{ .destination_id = sr.requester_window_id,
                                //                                                        .event_type     = x11::event::SelectionNotify, // SelectionNotify:
                                //                                                        .originator_id  = iter->time,                  // - time
                                //                                                        .message_type   = iter->requester_id,          // - requester
                                //                                                        .serial         = sr.selection_id,             // - selection
                                //                                                        .command        = iter->target_id,             // - target
                                //                                                        .lParam         = iter->property_id });        // - property
                                //}
                                //else // Add a new peer.
                                if (iter == incr_transfer.end())
                                {
                                    iter = incr_transfer.emplace(iter);
                                }
                                iter->data         = std::move(clipdata_utf8);
                                iter->requester_id = sr.requester_window_id;
                                iter->property_id  = sr.property_id;
                                iter->target_id    = sr.target_id;
                                iter->time         = sr.time;
                                session.accumrq(batch_buffer, x11::req::change_window_attrs{ .window_id = sr.requester_window_id }, // Track property delete on remote window.
                                    x11::req::change_window_attrs::payload{ .event_mask = x11::event::mask::PropertyChange });
                                session.accumrq(batch_buffer, x11::req::change_property{ .window_id = sr.requester_window_id,
                                                                                         .property  = sr.property_id,
                                                                                         .type      = session.atom_incr }, // "INCR"
                                                                                    netxs::saturate_cast<ui32>(iter->data.size()));
                            }
                        }
                        // Notify remote window.
                        session.accumrq(batch_buffer, x11::req::send_event{ .destination_id = destination_id,
                                                                            .event_type     = x11::event::SelectionNotify, // SelectionNotify:
                                                                            .originator_id  = sr.time,                     // - time
                                                                            .message_type   = sr.requester_window_id,      // - requester
                                                                            .serial         = sr.selection_id,             // - selection
                                                                            .command        = sr.target_id,                // - target
                                                                            .lParam         = sr.property_id });           // - property
                    });
                    continue;
                }
                //else if (type == session.xkb_first_event && mfocus.is_os_focused()) // XKB Notify.
                //{
                //    auto xkb_ev = netxs::start_lifetime_as<x11::req::xkb::event::any>(read_buffer.data());
                //    if (xkb_ev.xkb_type == x11::req::xkb::event::MapNotify) // Layout changed.
                //    {
                //        if constexpr (debugmode) log("%% XkbMapNotify received. Keyboard map changed.", prompt::x11);
                //        //load_keyboard_map();
                //        //_query_latin_layout();
                //    }
                //    else if (xkb_ev.xkb_type == x11::req::xkb::event::StateNotify) // Modifiers changed.
                //    {
                //        auto state_ev = netxs::start_lifetime_as<x11::req::xkb::event::state_notify>(read_buffer.data());
                //        if constexpr (debugmode) log("XkbStateNotify: locked_mods=0x%% active_group=%%", utf::to_hex(state_ev.locked_mods), (si32)state_ev.group);
                //        _set_keyboard_led_state(state_ev.locked_mods);
                //        //_set_current_layout_group(state_ev.group);
                //    }
                //}
                sys_command(syscmd::update);
            }
            break_break:
            window_cleanup();
            if constexpr (debugmode) log("window_message_pump ended");
        }
        void window_initialize()
        {
            _keybd_load_layouts();
            _keybd_turn_layout(0);
            compose.load();
            session.listen_root_events();
            session.query_device(x11::req::xi2::dev_type::all_devices);
            session.activate_xinput2(master.fg_hWnd);
            session.activate_xinput2(master.bg_hWnd);
            session.activate_xinput2(master.wm_hWnd);
            hidden_coor = session.x11_display_size - dot_11;
            session.send_batch([&](auto& batch_buffer)
            {
                session.set_mouse_input(batch_buffer, master.bg_hWnd, faux);
                session.set_mouse_input(batch_buffer, master.wm_hWnd, faux);
                for (auto& l : layers)
                {
                    auto& s = l.get();
                    // Move all windows off screen.
                    session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.fg_hWnd, },
                                                  x11::req::configure_window::payload{ .x = (si16)hidden_coor.x,
                                                                                       .y = (si16)hidden_coor.y });
                    session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.bg_hWnd, },
                                                  x11::req::configure_window::payload{ .x = (si16)hidden_coor.x,
                                                                                       .y = (si16)hidden_coor.y });
                    session.accumrq(batch_buffer, x11::req::configure_window{ .window_id = (ui32)s.wm_hWnd, },
                                                  x11::req::configure_window::payload{ .x = (si16)hidden_coor.x,
                                                                                       .y = (si16)hidden_coor.y });
                    session.accumrq(batch_buffer, x11::req::map_window{ .window_id = (ui32)s.fg_hWnd });
                    session.accumrq(batch_buffer, x11::req::map_window{ .window_id = (ui32)s.bg_hWnd });
                    session.accumrq(batch_buffer, x11::req::map_window{ .window_id = (ui32)s.wm_hWnd });
                    // Put transparent pixel to the upper-left corner (the one visible window dot at hidden_coor).
                    session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.fg_hWnd,
                                                                        .gc_id       = (ui32)s.fg_hdc });
                    session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.bg_hWnd,
                                                                        .gc_id       = (ui32)s.bg_hdc });
                    // It will be filled in x11::event::ConfigureNotify.
                    //session.accumrq(batch_buffer, x11::req::poly_point{ .drawable_id = (ui32)s.wm_hWnd,
                    //                                                    .gc_id       = (ui32)s.wm_hdc });
                }
            });
        }
        void window_shutdown()
        {
            window_pass_focus();
            _close_command((ui32)master.hWnd);
        }
        void window_cleanup() { /*do nothing on X11*/ }
        void window_set_title(view utf8)
        {
            session.window_set_title(master.wm_hWnd, utf8);
        }
        fp2d mouse_get_pos()
        {
            return current_mouse_pos;
        }
        void mouse_capture_impl()
        {
            captured_pointer_id = master_pointer_id;
            if constexpr (debugmode)
            {
                session.sendrq<x11::req::xi2::grab_device>({ .major_opcode = session.xi2_major_opcode,
                                                             .window_id    = (ui32)master.wm_hWnd,
                                                             .device_id    = master_pointer_id }, {},
                [&](auto& ev, view payload)
                {
                    if (ev.type != x11::event::Error)
                    {
                        auto reply = netxs::start_lifetime_as<x11::req::xi2::grab_device::reply>(payload.data());
                        log("%%  Grab device reply: status=%% (%%)", prompt::x11, (si32)reply.status,
                            reply.status == x11::req::xi2::grab_device::StatusGrabSuccess     ? "StatusGrabSuccess"     :
                            reply.status == x11::req::xi2::grab_device::StatusAlreadyGrabbed  ? "StatusAlreadyGrabbed"  :
                            reply.status == x11::req::xi2::grab_device::StatusGrabInvalidTime ? "StatusGrabInvalidTime" :
                            reply.status == x11::req::xi2::grab_device::StatusGrabNotViewable ? "StatusGrabNotViewable" :
                            reply.status == x11::req::xi2::grab_device::StatusGrabFrozen      ? "StatusGrabFrozen"      : "unknown");
                    }
                });
            }
            else
            {
                session.sendrq<x11::req::xi2::grab_device>({ .major_opcode = session.xi2_major_opcode,
                                                             .window_id    = (ui32)master.wm_hWnd,
                                                             .device_id    = master_pointer_id });
            }
        }
        void mouse_release_impl()
        {
            session.sendrq<x11::req::xi2::ungrab_device>({ .major_opcode = session.xi2_major_opcode,
                                                           .device_id    = captured_pointer_id });
        }
        bool mouse_catch_outside(si32 button_id)
        {
            auto ok = faux;
            auto ctrl_click = button_id == 1                                  // Detect Ctrl+LeftClick
                           && !master.effective_area.hittest(mouse_get_pos()) // outside our window.
                           && ctrl_pressed();                                 //
            if (ctrl_click) // Try to join (or drop if focused) other window to our group focus.
            {
                if constexpr (debug_foci) log("Ctrl+Click outside the window");
                if (auto target_window = session.sync_query_pointer()) // Get target_window id from the atom_vtmx property.
                {
                    ok = true;
                    if constexpr (debug_foci) log(ansi::clr(greenlt, "The group focus command is accepted by hwnd=", utf::to_hex(target_window)));
                    auto [group_copy, contains] = mfocus.copy_group(target_window);
                    auto group_view = view{ (char*)group_copy.data(), group_copy.size() * sizeof(group_copy[0]) };
                    if (!contains) // Toggle focus.
                    {
                        if constexpr (debug_foci) log(ansi::clr(greenlt, " sending ipc::main_focus to hwnd=", utf::to_hex(target_window)));
                        if (window_post_message(target_window, ipc::main_focus, group_view)) // Try to join the target_window.
                        {
                            keybd_send_state_to(target_window);
                            mfocus.insert(target_window);
                            send_join_focus_excluding(group_copy, target_window); // Update the rest of neighbors on success.
                        }
                    }
                    else
                    {
                        if constexpr (debug_foci) log(ansi::clr(greenlt, " sending ipc::pass_focus to hwnd=", utf::to_hex(target_window)));
                        window_post_command(target_window, ipc::pass_focus);
                    }
                }
                else
                {
                    log(ansi::err("Failed to send the group focus invite"));
                }
            }
            return ok;
        }
        bool input_read(view packet)
        {
            //if constexpr (debugmode) log("Beg ----------------------------------------");//, "Packet in hex:\n", utf::buffer_to_hex(packet, true));
            auto d = netxs::start_lifetime_as<x11::req::xi2::event::base>(packet.data());
            last_x11_timestamp = d.time;
            //if constexpr (debug_foci) log("last_x11_timestamp=%%", last_x11_timestamp);
            auto device_id = d.deviceid;
            auto is_master = session.input_devices[d.deviceid].is_master;
            //if constexpr (debugmode) log("XInput2: %% evtype=%% deviceid=%% '%%' is_master=%%", x11::req::xi2::event::names[d.evtype], d.evtype, d.deviceid, session.input_devices[d.deviceid].name, is_master);

            if (d.evtype == x11::req::xi2::event::DeviceChanged) // Layout changed? Mouse DPI changed?
            {
                auto dc = netxs::start_lifetime_as<x11::req::xi2::event::device_changed>(packet.data());
                if constexpr (faux && debugmode) log("  DeviceChanged: deviceid=%% '%%' reason=%%(%%) classes=%% source_dev_id=%% '%%'",//\n packet:\n%%",
                    dc.header.deviceid, session.input_devices[dc.header.deviceid].name,
                    dc.reason == x11::req::xi2::event::device_changed::SlaveSwitch ? "SlaveSwitch" : (dc.reason == x11::req::xi2::event::device_changed::DeviceChange ? "DeviceChange" : "unknown"), (si32)dc.reason,
                    dc.num_classes, dc.sourceid, session.input_devices[dc.sourceid].name);//, utf::buffer_to_hex(packet, true));
                if (dc.reason == x11::req::xi2::event::device_changed::DeviceChange) // Update physical device.
                {
                    packet.remove_prefix(sizeof(dc));
                    session.input_devices[dc.sourceid].axes.clear();
                    session.sync_device_classes(dc.num_classes, packet);
                }
            }
            else if (d.evtype == x11::req::xi2::event::HierarchyChanged)
            {
                auto hc = netxs::start_lifetime_as<x11::req::xi2::event::hierarchy_changed>(packet.data());
                if constexpr (debugmode) log("  HierarchyChanged: deviceid=%% '%%' info_count=%% flags=0x%%",//\n packet:\n%%",
                    hc.header.deviceid, session.input_devices[hc.header.deviceid].name,
                    hc.num_info, utf::to_hex(hc.flags));//, utf::buffer_to_hex(packet, true));

                if (packet.size() >= sizeof(hc) + hc.num_info * sizeof(x11::req::xi2::event::hierarchy_changed::info))
                {
                    auto info_ptr = packet.data() + sizeof(hc);
                    for (auto i = 0u; i < hc.num_info; ++i)
                    {
                        auto inf = netxs::start_lifetime_as<x11::req::xi2::event::hierarchy_changed::info>(info_ptr + (i * sizeof(x11::req::xi2::event::hierarchy_changed::info)));
                        if constexpr (debugmode) log("\tdeviceid=%% '%%' attachment=%% use=%% enabled=%% flags=0x%%(%%)",
                                inf.deviceid, session.input_devices[inf.deviceid].name, inf.attachment, (ui32)inf.use, (ui32)inf.enabled, utf::to_hex(inf.flags),
                                utf::concat(inf.flags & x11::req::xi2::event::hierarchy_changed::MasterAdded    ? "MasterAdded | "    : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::MasterDeleted  ? "MasterDeleted | "  : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::SlaveAdded     ? "SlaveAdded | "     : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::SlaveRemoved   ? "SlaveRemoved | "   : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::SlaveAttached  ? "SlaveAttached | "  : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::SlaveDetached  ? "SlaveDetached | "  : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::DeviceEnabled  ? "DeviceEnabled | "  : "",
                                            inf.flags & x11::req::xi2::event::hierarchy_changed::DeviceDisabled ? "DeviceDisabled | " : ""));
                        if (inf.flags & (x11::req::xi2::event::hierarchy_changed::MasterAdded | x11::req::xi2::event::hierarchy_changed::SlaveAdded))
                        {
                            session.query_device(inf.deviceid);
                        }
                        if (inf.flags & (x11::req::xi2::event::hierarchy_changed::MasterDeleted | x11::req::xi2::event::hierarchy_changed::SlaveRemoved))
                        {
                            session.input_devices.erase(inf.deviceid);
                        }
                        if (inf.flags & x11::req::xi2::event::hierarchy_changed::DeviceEnabled)
                        {
                            session.input_devices[inf.deviceid].enabled = true;
                        }
                        if (inf.flags & x11::req::xi2::event::hierarchy_changed::DeviceDisabled)
                        {
                            session.input_devices[inf.deviceid].enabled = faux;
                        }
                    }
                }
                else
                {
                    log("%%Error: HierarchyChanged packet payload truncated", prompt::x11);
                }
            }
            //else if (d.evtype == x11::req::xi2::event::PropertyEvent)
            //{
            //    if constexpr (debugmode) log(ansi::clr(greenlt, "XI2: Property changed"));
            //    _keybd_request_state();
            //}
            else if (is_master) // Ignore slave devices.
            {
                if (d.evtype == x11::req::xi2::event::KeyPress || d.evtype == x11::req::xi2::event::KeyRelease)
                {
                    //last_x11_timestamp = d.time;
                    //if constexpr (debug_foci) log("key: last_x11_timestamp=%%", last_x11_timestamp);
                    auto k = netxs::start_lifetime_as<x11::req::xi2::event::km>(packet.data());
                    auto is_pressed = d.evtype == x11::req::xi2::event::KeyPress;
                    auto keycode    = k.detail & 0xFF; // Native keycode.
                    auto repeated   = is_pressed && netxs::get_bit(vkstat, keycode);
                    auto layout_id  = (byte)(k.group.effective & 0x03);
                    auto modifiers  = (ui16)k.mods.effective;
                    netxs::set_bit(vkstat, keycode, is_pressed);
                    _set_keyboard_led_state(k.mods.locked); // NumLocks.
                    if (xlayout != layout_id)
                    {
                        keybd_turn_layout(layout_id);
                    }
                    auto keystat = is_pressed ? (repeated ? input::key::repeated : input::key::pressed) : input::key::released;
                    auto [symcode, compose_mods] = _process_shift_level(keycode, modifiers, layout_id);
                    auto unicode = x11::key::sym_to_unicode(symcode);
                    auto cluster = utf::to_utf_from_code(unicode);
                    auto virtcod = 0;
                    auto extflag = 0;
                    auto scancod = std::max(0, (si32)keycode - 8);
                    auto latin_keysym = _get_keysym(keycode, hkl_latin);
                    auto latin_keyall = input::key::xkb_to_all((ui32)latin_keysym);
                    if (latin_keyall)
                    {
                        auto& keyrec = input::key::map::data(latin_keyall);
                        virtcod = keyrec.vkey;
                        extflag = keyrec.extflag;
                        //scancod = keyrec.scan;
                    }
                    else
                    {
                        virtcod = keycode_to_vkey[keycode];
                    }
                    if (is_pressed)
                    {
                        std_compose_retry:
                        auto res = compose.process_keysym(symcode, compose_mods);
                        if (res.stat == x11::compose::status::matching)
                        {
                            if constexpr (debugmode) log(ansi::clr(greenlt, "composing in progress"));
                            //todo send preview for deadkeys
                            return true;
                        }
                        else if (res.stat == x11::compose::status::completed)
                        {
                            if constexpr (debugmode) log(ansi::clr(greenlt, "got compose result: utf8='%%' keysym=%%"), res.utf8, x11::key::sym_to_name(res.symcode));
                            if (!res.utf8.empty()) cluster = res.utf8;
                            if (res.symcode) // Figure out a new key.
                            {
                                symcode = res.symcode;
                                if (auto keyall = input::key::xkb_to_all(symcode))
                                {
                                    auto& r = input::key::map::data(keyall);
                                    latin_keyall = keyall;
                                    virtcod = r.vkey;
                                    extflag = r.extflag;
                                }
                            }
                        }
                        else if (res.stat == x11::compose::status::completed_wait) // Consume the result and retry.
                        {
                            auto res_cluster = text{};
                            if constexpr (debugmode) log(ansi::clr(greenlt, "got awaited result: utf8='%%' keysym=%%"), res.utf8, x11::key::sym_to_name(res.symcode));
                            if (!res.utf8.empty()) res_cluster = res.utf8;
                            if (res.symcode) // Figure out a new key.
                            {
                                auto res_virtcod = 0;
                                auto res_extflag = 0;
                                if (auto keyall = input::key::xkb_to_all(res.symcode))
                                {
                                    auto& r = input::key::map::data(keyall);
                                    latin_keyall = keyall;
                                    res_virtcod = r.vkey;
                                    res_extflag = r.extflag;
                                }
                                _keybd_send_state(keycode, latin_keyall, modifiers, layout_id, res_virtcod, keystat, scancod, res_extflag, res_cluster);
                            }
                            else
                            {
                                keybd_send_input(res_cluster, input::keybd::type::imeinput);
                            }
                            goto std_compose_retry;
                        }
                        else if (res.stat == x11::compose::status::invalidated)
                        {
                            if constexpr (debugmode) log(ansi::clr(greenlt, "compose invalidated: %%"), utf::debase437(cluster));
                            if (compose.input_backup.empty())
                            {
                                // Plain symbol.
                            }
                            else // Missed. Reset the state and retry.
                            {
                                compose.reset();
                                goto std_compose_retry;
                            }
                        }
                        else if (res.stat == x11::compose::status::inactive)
                        {
                            if constexpr (debugmode) log(ansi::clr(greenlt, "compose inactive: %%"), utf::debase437(cluster));
                        }
                    }
                    if constexpr (debugmode)
                    {
                        log("sourceid: %% '%%' Key%%: keycode=%% sym=%% name=%% test_name_to_sym=%% mods=0x%% leds=0x%% layout_idx=%%", k.sourceid, session.input_devices[k.sourceid].name, is_pressed ? (repeated ? "Repeat" : "Press") : "Release", keycode, utf::to_hex(symcode), x11::key::sym_to_name(symcode), utf::to_hex(x11::key::name_to_sym(x11::key::sym_to_name(symcode))), utf::to_hex(k.mods.effective), utf::to_hex(led_state), (si32)layout_id);
                        log("    mods:    pressed=%% latched=%% locked=%% effective=%%", utf::to_bin((byte)k.mods.pressed), utf::to_bin((byte)k.mods.latched), utf::to_bin((byte)k.mods.locked), utf::to_bin((byte)k.mods.effective));
                        log("  layout:    pressed=%% latched=%% locked=%% effective=%%", (si32)k.group.base_group, (si32)k.group.latched, (si32)k.group.locked, (si32)k.group.effective);
                        //keybd_print_vkstat("KeyPress");
                    }
                    _keybd_send_state(keycode, latin_keyall, modifiers, layout_id, virtcod, keystat, scancod, extflag, cluster);
                }
                else if (d.evtype == x11::req::xi2::event::ButtonPress
                      || d.evtype == x11::req::xi2::event::ButtonRelease
                      || d.evtype == x11::req::xi2::event::Motion)
                {
                    master_pointer_id = device_id;
                    auto m = netxs::start_lifetime_as<x11::req::xi2::event::km>(packet.data());
                    auto& dev = session.input_devices[m.sourceid];
                    auto emulated = !!(m.flags & x11::req::xi2::event::km::PointerEmulated);
                    //auto xi_mods = m.mods.effective;
                    auto mouse_coor = fp2d{ m.root_x.to_fp32(), m.root_y.to_fp32() };
                    auto moved = _check_if_mouse_moved(mouse_coor, faux);
                    if constexpr (faux && debugmode)
                    {
                        static auto start_time = datetime::now();
                        auto rel_mouse_coor = fp2d{ m.event_x.to_fp32(), m.event_y.to_fp32() };
                        log("%%Mouse: %% sourceid=%% '%%' coor=%% rel_coor=%% wincoor=%% mods=0x%% flags=0x%% emulated=%%", prompt::x11,
                            ansi::clr(yellowlt, datetime::round<si32>(datetime::now() - start_time), "ms"), m.sourceid, session.input_devices[m.sourceid].name,
                            moved ? ansi::clr(tint::greenlt, mouse_coor) : utf::concat(mouse_coor),
                            moved ? ansi::clr(tint::greenlt, rel_mouse_coor) : utf::concat(rel_mouse_coor),
                            mouse_coor - rel_mouse_coor,
                            utf::to_hex(m.mods.effective), utf::to_hex(m.flags), (si32)emulated);
                    }
                    if (d.evtype != x11::req::xi2::event::Motion && !emulated) // ButtonPress or ButtonRelease.
                    {
                        //last_x11_timestamp = d.time;
                        //if constexpr (debug_foci) log("btn: last_x11_timestamp=%%", last_x11_timestamp);
                        auto is_pressed = d.evtype == x11::req::xi2::event::ButtonPress;
                        auto button_id  = m.detail;
                        if (is_pressed && mouse_catch_outside(button_id)) // Group focus with another window by Ctrl+LeftClick
                        {
                            return true;
                        }
                        else if (ontop_state && is_pressed && (button_id <= 3 || button_id >= 8/*exclude mouse wheel*/)) // Forward the input focus to our main window.
                        {
                            if (!mfocus.is_os_focused())
                            {
                                if constexpr (debugmode) log(ansi::clr(tint::greenlt, utf::fprint("  Try to set focus by mouse click")));
                                _set_focus((ui32)master.wm_hWnd, m.event); // m.event == master.fg_hWnd
                            }
                        }
                        if (is_pressed && !moved) // Sync mouse position before any click (click on unfocused window).
                        {
                            mouse_moved();
                        }
                        if constexpr (debugmode) log("  Mouse Button%%: bttn_id=%%", is_pressed ? "Press" : "Release", button_id);
                        // Workaround bug with pressed buttons right after startup.
                        if (is_pressed || stream.m.buttons) // Filter fake button release.
                        {
                                 if (button_id == 1) mouse_press(bttn::left,   is_pressed);
                            else if (button_id == 2) mouse_press(bttn::middle, is_pressed);
                            else if (button_id == 3) mouse_press(bttn::right,  is_pressed);
                            //else if (button_id == 4 && is_pressed) mouse_wheel(120, 0);  // WheelUp -> WHEEL_DELTA (120)
                            //else if (button_id == 5 && is_pressed) mouse_wheel(-120, 0); // WheelDn -> -WHEEL_DELTA (-120)
                            //else if (button_id == 6 && is_pressed) mouse_wheel(120, 1); // WheelLeft
                            //else if (button_id == 7 && is_pressed) mouse_wheel(-120, 1);  // WheelRight
                            else if (button_id == 8) mouse_press(bttn::xbutton1, is_pressed);
                            else if (button_id == 9) mouse_press(bttn::xbutton2, is_pressed);
                        }
                    }
                    //else if (d.evtype == x11::req::xi2::event::Motion)
                    //{
                    //}
                    if (m.valuators_len > 0)
                    {
                        auto mask_ptr = m.valuators_mask_ptr(packet.data());
                        auto data_ptr = m.valuators_data_ptr(packet.data());
                        auto data_index = 0u;
                        for (auto word_idx = 0u; word_idx < (ui32)m.valuators_len; ++word_idx)
                        {
                            auto mask = mask_ptr[word_idx];
                            while (mask)
                            {
                                auto bit_idx = std::countr_zero(mask);
                                auto axis = (word_idx * 32) + bit_idx;
                                auto axis_value = netxs::start_lifetime_as<fx32>(data_ptr + data_index);
                                data_index++;
                                auto current_value = axis_value.to_fp64();
                                //if constexpr (debugmode) log("\t Axis %% changed to fp64=%%", axis, current_value);
                                if (dev.axes.size() <= axis) dev.axes.resize(axis + 1);
                                auto& axis_info = dev.axes[axis];
                                auto delta = std::exchange(axis_info.last_val, current_value) - current_value;
                                if (axis_info.is_scroll)
                                {
                                    //todo test
                                    //static auto kk = 1.0;
                                    //kk = std::clamp(kk + (delta > 0 ? 0.1 : -0.1), 0.0, 1.0);
                                    //layer_opacity((ui32)master.fg_hWnd, kk);
                                    wdelta = axis_info.inc_step;
                                    if (os::dtvt::wheelrate) delta *= os::dtvt::wheelrate;
                                    axis_info.vertical ? mouse_wheel(delta, faux)
                                                       : mouse_wheel(delta, true);
                                    //if constexpr (debugmode) log("\t delta=%% cur_val=%% (fullstep=%%)", delta, current_value, wdelta);
                                }
                                mask &= mask - 1;
                            }
                        }
                    }
                }
                else if (d.evtype == x11::req::xi2::event::Enter || d.evtype == x11::req::xi2::event::Leave)
                {
                    master_pointer_id = device_id;
                    auto f = netxs::start_lifetime_as<x11::req::xi2::event::focus>(packet.data());
                    auto hover = d.evtype == x11::req::xi2::event::Enter;
                    if constexpr (debugmode) log("%%Hover: sourceid=%% '%%' mode=%% mods=0x%% leds=0x%% hover=%% event_id=%% child_id=%% detail=%%", prompt::x11, f.sourceid, session.input_devices[f.sourceid].name, (si32)f.mode, utf::to_hex(f.mods.effective), utf::to_hex(f.mods.locked), (si32)hover, utf::to_hex_0x(f.event_window_id), utf::to_hex_0x(f.child_window_id), (si32)f.detail);
                    auto forced = hover;
                    if (!hover && !mouse_captured() && f.event_window_id == master.wm_hWnd) // Check if pointer hits our visible window.
                    {
                        if (auto window_under_pointer = session.sync_query_pointer())
                        {
                            hover = session.is_our_resource_id(window_under_pointer);
                        }
                        forced = true;
                    }
                    if (is_foreground_window == (f.event_window_id != master.wm_hWnd) || forced) // Filter out the events caused by capturing.
                    {
                        _set_keyboard_led_state(f.mods.locked); // Sync CapsLock/NumLock/ScrollLock.
                        auto changed = std::exchange(is_hovered_window, hover || mouse_captured()) != is_hovered_window;
                        if (changed)
                        {
                            if constexpr (debugmode)
                            {
                                static auto i = 0;
                                log(ansi::clr(magentalt, utf::fprint("Is_hovered changed to: %% i=%%", is_hovered_window, i++)));
                            }
                            if (is_hovered_window) // f.mode==0(Normal) when mouse leaving by moving out; f.mode!=0 when the mouse pointer is grabbed by another window on key down (captured).
                            {
                                session.query_device(f.sourceid); // Load current axes.
                            }
                            else
                            {
                                mouse_leave();
                            }
                        }
                    }
                }
                else if (d.evtype == x11::req::xi2::event::FocusIn || d.evtype == x11::req::xi2::event::FocusOut)
                {
                    auto f = netxs::start_lifetime_as<x11::req::xi2::event::focus>(packet.data());
                    auto focused = d.evtype == x11::req::xi2::event::FocusIn;
                    if constexpr (debugmode) log("%%Focus: root_win_id=0x%% event_win_id=0x%% child_win_id=0x%% \n\tsource_dev_id=%% '%%' mods=0x%% leds=0x%% focused=%% layout=%%", prompt::x11,
                        utf::to_hex(f.root_window_id), utf::to_hex(f.event_window_id), utf::to_hex(f.child_window_id),
                        f.sourceid, session.input_devices[f.sourceid].name, utf::to_hex(f.mods.effective), utf::to_hex(f.mods.locked), (si32)focused, (si32)f.group.effective);
                    _set_keyboard_led_state(f.mods.effective); // Sync CapsLock/NumLock/ScrollLock.
                    if (focused != mfocus.is_os_focused())
                    {
                        if constexpr (debugmode) log(ansi::clr(tint::greenlt, utf::fprint("  Focus changed2: focused=%%", focused)));
                        if (focused)
                        {
                            keybd_read_vkstat();
                        }
                        else
                        {
                            recv_buffers.clear();
                            mouse_release();
                        }
                        focus_event(focused);
                    }
                }
            }
            return true;
        }
        void window_focus_updated()
        {
            _check_foreground_state();
        }
        void sync_os_settings()
        {
            wdelta = 1.f;
            blinks.rate = blinks.init;
        }
    };
}

#else // if defined(__APPLE__)

namespace netxs::gui
{
    struct window : winbase
    {
        window(auto&& ...Args)
            : winbase{ Args... }
        { }
        void clipboard_set(input::clipdata& /*clipdata*/) {}
        bool keybd_test_pressed(si32 /*virtcod*/, si32 /*keycode*/ = 0) { return true; /*!!(vkstat[virtcod] & 0x80);*/ }
        bool keybd_test_pressed_ex(si32 /*virtcod*/, si32 /*keycode*/ = 0) { return true; /*!!(vkstat[virtcod] & 0x80);*/ }
        bool keybd_test_toggled(si32 /*virtcod*/) { return true; /*!!(vkstat[virtcod] & 0x01);*/ }
        bool keybd_read_pressed(si32 /*virtcod*/, si32 /*key_all*/) { return true; /*!!(::GetAsyncKeyState(virtcod) & 0x8000);*/ }
        void keybd_sync_shift(bool /*async*/) {}
        si32 keybd_conv_keyid2media(si32 /*keyid*/) { return 0; }
        si32 keybd_conv_media2keyid(si32 /*mediakey*/) { return input::key::undef; }
        bool keybd_read_media(si16 /*cmd*/, ui16 /*uDevice*/, ui16 /*dwKeys*/) { return 0; }
        void keybd_load_vkstat(view /*new_vkstat*/) {}
        void keybd_wipe_vkstat() {}
        void keybd_read_vkstat() {}
        si32 keybd_read_state() { return 0; }
        si32 keybd_test_state() { return 0; }
        void keybd_print_vkstat(text /*s*/) {}
        view keybd_view_vkstat() { return view{}; }
        void keybd_turn_layout(ui32 /*hkl*/) {}
        void keybd_sync_layout() {}
        bool layer_create(layer& /*s*/, twod /*win_coord*/ = {}, twod /*grid_size*/ = {}, dent /*border_dent*/ = {}, twod /*cell_size*/ = {}) { return faux; }
        void layers_move() {}
        void layers_present() {}
        void layer_timer_start(layer& /*s*/, span /*elapse*/, ui32 /*eventid*/) {}
        void layer_timer_stop(layer& /*s*/, ui32 /*eventid*/) {}
        void layer_sync_bits(layer& /*s*/, rect /*area*/, bool /*zeroize*/ = faux) {}
        void window_sync_taskbar(si32 /*new_state*/) {}
        rect window_get_fs_area(rect window_area) { return window_area; }
        bool window_post_message(arch /*target*/, si32 /*command*/, view /*block*/) {}
        void window_post_command(arch /*target*/, si32 /*command*/, arch /*lParam*/ = {}) {}
        cont window_recv_command(arch /*lParam*/) { return cont{}; }
        void window_make_foreground(ui32 /*target_id*/) {}
        void window_make_focused_impl() {}
        void window_make_exposed() {}
        void window_make_topmost(bool) {}
        ui32 window_get_focused() {}
        void window_message_pump() {}
        void window_initialize() {}
        void window_shutdown() {}
        void window_cleanup() {}
        void window_set_title(view /*utf8*/) {}
        fp2d mouse_get_pos() { return fp2d{}; }
        void mouse_capture_impl() {}
        void mouse_release_impl() {}
        bool mouse_catch_outside(si32 /*button_id*/) { return faux; }
        void sync_os_settings() {}
    };
}

#endif