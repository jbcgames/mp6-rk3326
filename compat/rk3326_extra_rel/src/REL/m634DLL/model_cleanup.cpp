#include <vector>
#include "REL/framework/model.h"

// Deletes the owned models and clears their list.
void fn_1_CF58(std::vector<OwnedModel *> *models)
{
    OwnedModel **first = models->data();
    OwnedModel **last = (models->data() + models->size());
    while (first != last)
        delete *first++;
    models->clear();
}
