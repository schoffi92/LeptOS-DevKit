/* SPDX-License-Identifier: LGPL-2.1-only
 * effect.c - opens an effect's library (shelf.h), and looks whether all of
 * it is there. */
#include <dlfcn.h>
#include <string.h>
#include "shelf.h"

static int parts_there(const struct sacl_effect *f)
{
    if (!f->id || !f->name || !f->create || !f->destroy || !f->set || !f->get || (f->param_count && !f->params) || f->param_count > 256) return 0;
    if (f->ports ? !f->ports->process || !f->ports->ins || !f->ports->outs || f->ports->ins > SACL_MAX_PORTS || f->ports->outs > SACL_MAX_PORTS : !f->process) return 0;
    if (f->send && (!f->send->name || !f->send->file || !f->send->take)) return 0;
    for (uint32_t i = 0; i < f->param_count; i++) {
        const struct sacl_param *p = &f->params[i];
        if (!p->id || !p->name || !(p->min <= p->max)) return 0;
        if (p->flags & SACL_TEXT && (!f->text || !f->text->set || !f->text->get)) return 0;
        if (p->flags & SACL_FILE && (!f->files || !f->files->load || !f->files->install || !f->files->collect || !f->files->unload)) return 0;
        if (p->flags & SACL_SAVE && (!f->files || !f->files->save)) return 0;
    }
    return 1;
}

const struct sacl_effect *sacl_effect_open(const char *library, const char *id)
{
    const struct sacl_effect *(*entry)(void) = 0;
    void *lib = dlopen(library, RTLD_NOW | RTLD_LOCAL);
    if (lib) *(void **)&entry = dlsym(lib, "sacl_effect_entry");
    const struct sacl_effect *fx = entry ? entry() : 0;
    return fx && fx->api == SACL_EFFECT_API && parts_there(fx) && !strcmp(fx->id, id) ? fx : 0;
}
