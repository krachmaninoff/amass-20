#ifndef AMASS20_FACTORY_H
#define AMASS20_FACTORY_H
#include "voice.h"

enum { CLASSIC_COUNT=48, FACTORY_COUNT=CLASSIC_COUNT+RACK_COUNT-1 };
unsigned factory_rack(unsigned index);
enum { RECIPE_COUNT=10 };
typedef struct {
    int program, focus;
    const char *name, *path, *try_it, *listen;
} Recipe;
extern const Recipe recipes[RECIPE_COUNT];

/* Copy to a control-side Sound. Bad index/null destination: false, no write.
   Static ASCII name/help/category (14/34/4 chars max), NULL for bad indices. */
bool factory_load(unsigned index,Sound *dst);
const char *factory_name(unsigned index);
const char *factory_help(unsigned index);
const char *factory_category(unsigned index);
#endif
