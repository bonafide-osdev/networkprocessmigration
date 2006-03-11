//              ---- cap_main.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

static struct cap *net __attribute__((unused));

bool __attribute__((section("init"))) cap_init(void){
	// i cant think of anything we really need to do here
	// yeah we really need an ipc_cap to our network (direct to the driver)
	// but since we have started any processes yet
	net = NULL;
	// this is where the other ends remote_cap_t's connect to
	system.rcaps = create_captable();
	return true;
}

// Free the caps of a table from 'first' on, each one linked to the next
static void init_free_caps(struct cap_table *t, u32 first){
	for(u32 i = first; i < t->size; i++){
		t->table[i].info.free.next.id = 0;
		t->table[i].info.free.next.split.index = i+1;
		t->table[i].k_ref_count = 0;
		t->table[i].k_write_count = 0;
		t->table[i].kernel.type = free_cap_t;
		t->table[i].id.id = 0;
		t->table[i].id.split.index = i;
	}
	t->table[t->size-1].info.free.next.split.version = 0xFFF;
	t->first_free_cap.id = 0;
	t->first_free_cap.split.index = first;
}

// Make a table (or a new one, with no caps) a page bigger
static bool expand_table(struct cap_table *t){
	struct cap *old = t->table;
	size_t old_size = t->size;
	size_t used = old_size * sizeof(struct cap);
	size_t bytes = ((used + PAGE_SIZE - 1) / PAGE_SIZE + 1) * PAGE_SIZE;
	struct cap *bigger = valloc(bytes);
	if(bigger == NULL){
		return false;
	}
	for(pointer i = 0; i < bytes; i += PAGE_SIZE){
		pointer page = palloc();
		map_page((pointer)bigger + i, page, WRITABLE | PRESENT);
		pfree(page); // the mapping keeps it now
	}
	if(old != NULL){
		memcpy(bigger, old, used);
		free((pointer)old);
	}
	t->table = bigger;
	t->size = bytes / sizeof(struct cap);
	init_free_caps(t, old_size);
	return true;
}

// Take a cap from a table, making the table bigger if it's full
static struct cap *take_cap(struct cap_table *t, enum cap_type type){
	if(t->first_free_cap.split.version == 0xFFF){
		// need to allocate some more caps, a page outta do
		if(!expand_table(t)){
			return NULL;
		}
	}
	struct cap *c = &t->table[t->first_free_cap.split.index];
	t->first_free_cap.id = c->info.free.next.id;
	c->kernel.type = type;
	c->id.split.version++;
	return c;
}

struct cap *create_cap(enum cap_type type){
	if(running_thread() == NULL){
		return NULL;
	}
	return take_cap(running_proc()->caps, type);
}

struct cap *create_cap_p(struct process *p, enum cap_type type){
	if(p == NULL){
		return NULL;
	}
	return take_cap(p->caps, type);
}

struct cap_table *create_captable(void){
	struct cap_table *t = malloc(sizeof(struct cap_table));
	if(t == NULL){
		return NULL;
	}
	t->table = NULL;
	t->size = 0;
	if(!expand_table(t)){
		free((pointer)t);
		return NULL;
	}
	return t;
}

struct cap *create_rcap(enum cap_type type){
	if(system.rcaps == NULL){
		return NULL;
	}
	return take_cap(system.rcaps, type);
}

bool cap_check(cap_id cap, int type){
	struct cap_table *t = running_proc()->caps;
	if(cap.split.index >= t->size){
		return false;
	}
	struct cap *c = &t->table[cap.split.index];
	if(c->id.id != cap.id || c->kernel.type == free_cap_t){
		return false;
	}
	return type == any_cap_t || (int)c->kernel.type == type;
}

cap_id *cap_create_us( cap_id cap ){
	print("cap_create_us: NOT IMPLEMENTED\n");
	return (cap_id *)null;
}

cap_id cap_move( cap_id cap_donate , cap_id cap_to ){
	print("cap_move: NOT IMPLEMENTED\n");
	return (cap_id){ 0 };
}

bool cap_destroy( cap_id cap ){
	print("cap_destroy: NOT IMPLEMETED\n");
	return false;
}
