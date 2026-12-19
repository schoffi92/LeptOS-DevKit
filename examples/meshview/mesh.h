/*
 * mesh.h - meshes loaded from MD2, OBJ and FBX files, as a triangle soup
 * ready for glDrawArrays: every triangle has its own three vertices.
 *
 * A mesh has one or more frames (MD2 animations; OBJ and FBX have one),
 * each with a position and a normal per vertex. Texture coordinates are
 * the same in every frame. The triangles are split into parts, each with
 * one material: a colour and maybe a texture.
 *
 * Coordinates are GL's: y up, the model facing +z where the format says
 * where its front is (MD2's Quake axes are turned to these).
 */
#ifndef MESH_H
#define MESH_H

#include <stddef.h>

#define MESH_PATH_MAX 512

struct mesh_part {
    char name[64];
    int first, count;               /* vertices, in the soup */
    float color[4];                 /* RGBA, 0..1 */
    char texfile[MESH_PATH_MAX];    /* the texture's file, found on disk, or "" */
    unsigned char *texdata;         /* or the texture's bytes (FBX embeds them) */
    size_t texlen;
    unsigned gltex;                 /* the GL texture, made by lmesh.c (0: none) */
};

struct mesh_anim {
    char name[32];
    int first, last;                /* frames, 0-based, inclusive */
};

struct mesh {
    char format[8];                 /* "MD2", "OBJ", "FBX" */
    int nverts;                     /* 3 per triangle */
    int nframes;
    float *pos;                     /* nframes * nverts * 3 */
    float *nrm;                     /* nframes * nverts * 3 */
    float *uv;                      /* nverts * 2, or NULL */
    int nparts;
    struct mesh_part *parts;
    int nanims;
    struct mesh_anim *anims;
    char (*frame_names)[16];        /* nframes names (MD2), or NULL */
    float bmin[3], bmax[3];         /* over every frame */
    int src_vertices;               /* vertices in the file */
    int file_normals;               /* the file had normals (else made here) */
    char skin[MESH_PATH_MAX];       /* MD2: the skin named in the file */
};

/* Load a file, told apart by its contents (MD2's magic, FBX's header) or
   else its extension. NULL with the reason in err. */
struct mesh *mesh_load(const char *path, char *err, size_t errsz);
void mesh_free(struct mesh *m);

/* ---- for the loaders (mesh.c, fbx.c) ---- */

struct mbuild {
    float *pos, *nrm, *uv;
    int n, cap;
    int any_uv;
    struct mesh_part *parts;
    int nparts;
};

void mb_init(struct mbuild *b);
/* Start a part: the vertices added from now on use this material. */
int mb_part(struct mbuild *b, const char *name, const float color[4], const char *texfile);
/* Add one vertex: n and uv may be NULL (a zero normal is made later). */
int mb_vert(struct mbuild *b, const float p[3], const float *n, const float *uv);
/* Turn the builder into a one-frame mesh (empty parts dropped). */
struct mesh *mb_finish(struct mbuild *b, const char *format, char *err, size_t errsz);
void mb_free(struct mbuild *b);

/* Fill the zero normals of one frame from the faces around each vertex,
   smoothing across edges sharper than about 60 degrees only. */
void mesh_make_normals(float *pos, float *nrm, int nverts, int only_missing);
void mesh_bounds(struct mesh *m);

/* Helpers. */
unsigned char *mesh_read_file(const char *path, size_t *len);
void mesh_dirname(const char *path, char *out, size_t sz);
/* Find a file named `name` (any path, \ or /) near the model in `dir`:
   as given, in dir, then its base name in dir. 1 and fills out if found. */
int mesh_find_file(const char *dir, const char *name, char *out, size_t sz);

struct mesh *mesh_load_md2(const unsigned char *d, size_t len, const char *path,
                           char *err, size_t errsz);
struct mesh *mesh_load_obj(const char *text, size_t len, const char *path,
                           char *err, size_t errsz);
struct mesh *mesh_load_fbx(const unsigned char *d, size_t len, const char *path,
                           char *err, size_t errsz);

#endif
