/*
 * The FreeType modules LeptOS builds, in place of the stock list
 * (include/freetype/config/ftmodule.h). Chosen with
 * -DFT_CONFIG_MODULES_H=<leptos_ftmodule.h>. ftinit.c registers each one
 * named here; each must be compiled (src/user/mk/freetype.mk, FT_MODULES).
 * The stock list less hvf_driver_class (Apple's HVF fonts need Apple's
 * library).
 */
FT_USE_MODULE( FT_Module_Class, autofit_module_class )      /* the auto-hinter */
FT_USE_MODULE( FT_Driver_ClassRec, tt_driver_class )        /* TrueType, OpenType with TrueType outlines */
FT_USE_MODULE( FT_Driver_ClassRec, t1_driver_class )        /* PostScript Type 1 (.pfa, .pfb) */
FT_USE_MODULE( FT_Driver_ClassRec, cff_driver_class )       /* CFF, OpenType with CFF outlines (.otf) */
FT_USE_MODULE( FT_Driver_ClassRec, t1cid_driver_class )     /* PostScript CID-keyed */
FT_USE_MODULE( FT_Driver_ClassRec, pfr_driver_class )       /* Bitstream PFR */
FT_USE_MODULE( FT_Driver_ClassRec, t42_driver_class )       /* PostScript Type 42 */
FT_USE_MODULE( FT_Driver_ClassRec, winfnt_driver_class )    /* Windows .fon, .fnt */
FT_USE_MODULE( FT_Driver_ClassRec, pcf_driver_class )       /* X11 bitmap fonts (.pcf) */
FT_USE_MODULE( FT_Driver_ClassRec, bdf_driver_class )       /* bitmap fonts as text (.bdf) */
FT_USE_MODULE( FT_Module_Class, psaux_module_class )        /* PostScript helpers (Type 1, CFF, CID) */
FT_USE_MODULE( FT_Module_Class, psnames_module_class )      /* glyph names */
FT_USE_MODULE( FT_Module_Class, pshinter_module_class )     /* the PostScript hinter */
FT_USE_MODULE( FT_Module_Class, sfnt_module_class )         /* the sfnt tables TrueType and OpenType sit in */
FT_USE_MODULE( FT_Renderer_Class, ft_smooth_renderer_class ) /* anti-aliased glyphs */
FT_USE_MODULE( FT_Renderer_Class, ft_raster1_renderer_class ) /* monochrome glyphs */
FT_USE_MODULE( FT_Renderer_Class, ft_sdf_renderer_class )   /* signed distance fields, from outlines */
FT_USE_MODULE( FT_Renderer_Class, ft_bitmap_sdf_renderer_class ) /* ... and from bitmaps */
FT_USE_MODULE( FT_Renderer_Class, ft_svg_renderer_class )   /* SVG glyphs, through the app's hooks */
