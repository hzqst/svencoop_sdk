#ifndef MODELUTILS_H
#define MODELUTILS_H

class IEngineServer;
typedef struct studiohdr_s studiohdr_t;

extern IEngineServer *g_pEngineServer;

void *GetModelPtr(int modelIndex);
// The model of GET_MODEL_PTR as a studio header; NULL for no model or a sprite (the engine gives its msprite_t)
studiohdr_t *GetStudioHeader(void *model);
int SetBodygroupInt(void *model, int body, int group, int value);
int GetBodygroupInt(void *model, int body, int group);
int GetBodygroupSubmodelCountInt(void *model, int group);
int GetAttachmentCount(void *model);

#endif
