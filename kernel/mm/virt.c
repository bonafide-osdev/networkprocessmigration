//              ---- virt.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

u32 vk_master; // divide the 128meg address space into 32 blocks (ie 4meg)
struct vblock *vk_free; // the list of free memory
struct vblock *vk_inuse; // the list of memory that the systems using
struct vblock *vk_free2; // the free list for page-aligned memory
struct vblock *vk_free_blocks; // free blocks for vk_free2
u32 *vusmap; // the map of user-space memory
lock vk_lock;
lock vus_lock;
bool __attribute__((section("init")))  virt_init(void) {
	// setup virtual memory, not sure how yet ...
	pointer vend = mem_bottom;
	vk_master = 0x80000001; // the first block is used and the last block too
	// lets get back the parts of the first block that we can (anything after end)
	pmm_reference(vend);
	map_page(vend, palloc(), WRITABLE | PRESENT);
	vk_inuse = (struct vblock *)vend; // put it right after the kernel
	vk_inuse->start = KERNEL_START;
	vk_inuse->next = NULL;
	vk_inuse->size = (vend - KERNEL_START) + sizeof(struct vblock[2]);
	vk_free = (struct vblock *)vend + 1; // put it after the other one
	vk_free->start = vend + sizeof(struct vblock[2]);
	vk_free->next = NULL;
	vk_free->size = 0x400000 - vk_free->start;
	vk_free2 = NULL;
	release_lock(&vk_lock);
	release_lock(&vus_lock);
	vusmap = valloc(PAGE_SIZE);
	return true;
}

static void add_vkinuse(struct vblock *t){
	t->next = vk_inuse;
	vk_inuse = t;
}

static void add_free(struct vblock *t){
	t->next = vk_free;
	vk_free = t;
}

static void add_free2(struct vblock *t){
	t->next = vk_free2;
	vk_free2 = t;
}

// Put away a header that isn't describing any memory
static void add_free_block(struct vblock *t){
	t->next = vk_free_blocks;
	vk_free_blocks = t;
}

// Take a header for some page-aligned memory (lock_vk_blocks makes sure there is one)
static struct vblock *vk_block(void){
	struct vblock *b = vk_free_blocks;
	vk_free_blocks = b->next;
	return b;
}

// Lock vk_lock, with two headers there for vk_block
static bool lock_vk_blocks(void){
	while(grab_lock(&vk_lock)) ;
	while(vk_free_blocks == NULL || vk_free_blocks->next == NULL){
		release_lock(&vk_lock);
		struct vblock *t = malloc(sizeof(struct vblock) * 10);
		if(t == NULL){
			return false;
		}
		while(grab_lock(&vk_lock)) ;
		for(int i = 0; i < 10; i++){
			add_free_block(&t[i]);
		}
	}
	return true;
}

// Find an unused 4 meg block
static pointer new_block(void){
	int i = 0;
	if(vk_master == 0xFFFFFFFF){
		print("MALLOC: FAILED! FAILED!! FAILED!!!\n");
		return 0;
	}
	while(vk_master & (1UL << i)){
		i++;
	}
	vk_master |= (1UL << i);
	return (i * 0x400000);
}

void *malloc(size_t size){
	if(size != 0 && size % PAGE_SIZE == 0){ // whole pages
		return valloc(size);
	}
	pointer start = 0;
	while(grab_lock(&vk_lock)) ;
	struct vblock *t = vk_free , *p = NULL, *n;
	while(t != NULL && t->size < (size + sizeof(struct vblock))){
		p = t;
		t = t->next;
	}
	if(t != NULL){
		n = (struct vblock *)(t->start + size); // (right after our data)
		n->size = t->size - (size + sizeof(struct vblock));
		n->start = t->start + (size + sizeof(struct vblock));
		n->next = t->next;
		if(p != NULL){
			p->next = n;
		}else{
			vk_free = n;
		}
		t->size = size;
		add_vkinuse(t);
		start = t->start;
	}else{ // we have to find another block
		pointer block = (size <= 0x400000 - sizeof(struct vblock[2])) ? new_block() : 0;
		if(block == 0){
			release_lock(&vk_lock);
			return NULL;
		}
		n = (struct vblock *)block;
		n->start = block + sizeof(struct vblock);
		n->size = size;
		add_vkinuse(n);
		start = n->start;
		n = (struct vblock *)(start + size);
		n->start = start + size + sizeof(struct vblock);
		n->size = 0x400000 - size - sizeof(struct vblock[2]);
		add_free(n);
	}
	release_lock(&vk_lock);
	return (void *)start;
}

void *valloc(size_t size){
	if(size % PAGE_SIZE){
		print("VALLOC: use malloc(%lu) instead of valloc(%lu)!!!\n",size,size);
		return NULL;
	}
	if(size == 0 || size > 0x400000 || !lock_vk_blocks()){
		print("VALLOC: FAILED! FAILED!! FAILED!!!\n");
		return NULL;
	}
	struct vblock *p = NULL, *c = vk_free2;
	while(c != NULL && c->size < size){
		p = c;
		c = c->next;
	}
	if(c == NULL){ // none is big enough: get 4 meg more
		pointer block = new_block();
		if(block == 0){
			release_lock(&vk_lock);
			return NULL;
		}
		c = vk_block();
		c->start = block;
		c->size = 0x400000;
		add_free2(c);
		p = NULL;
	}
	struct vblock *t;
	if(c->size == size){ // all of it
		if(p == NULL){
			vk_free2 = c->next;
		}else{
			p->next = c->next;
		}
		t = c;
	}else{ // the start of it
		t = vk_block();
		t->start = c->start;
		t->size = size;
		c->start += size;
		c->size -= size;
	}
	add_vkinuse(t);
	pointer start = t->start;
	release_lock(&vk_lock);
	return (void *)start;
}

void free(pointer address){
	while(grab_lock(&vk_lock)) ;
	struct vblock *p = NULL, *t = vk_inuse;
	while(t != NULL && t->start != address){
		p = t;
		t = t->next;
	}
	if(t == NULL){
		print("FREE: 0x%lx doesnt exist in the list\n", address);
		release_lock(&vk_lock);
		return;
	}
	if(p == NULL){
		vk_inuse = t->next;
	}else{
		p->next = t->next;
	}
	if(t->start % PAGE_SIZE || t->size % PAGE_SIZE){ // no way it could be from vk_free2
		add_free(t);
	}else{
		// Whatever was mapped there isn't ours any more: it can be another
		// process's page directory
		for(pointer i = t->start; i < t->start + t->size; i += PAGE_SIZE){
			if(paddr_page(i) & PRESENT){
				unmap_page(i);
			}
		}
		add_free2(t);
	}
	release_lock(&vk_lock);
}

void vunfree(u32 start, u32 length){
	// force a virtual range to be disabled
	print("VUNFREE: FAILED for 0x%lx (0x%lx)\n",start,length);
}

static void vunfree_upage(unsigned long address){
	long page = address / 131072;
	long bitmap_number = page / 32;
	long bitmap_index = page % 32;
	vusmap[bitmap_number] |= (1 << bitmap_index);
}

static void vpage_ufree(unsigned long address){
	long page = address / 131072;
	long bitmap_number = page / 32;
	long bitmap_index = page % 32;
	vusmap[bitmap_number] = vusmap[bitmap_number] & ~(1 << bitmap_index);
}

bool check_addr(pointer address, size_t size){
	return address > KERNEL_END && address < 0xFFC00000 && size <= 0xFFC00000 - address;
}

pointer vusalloc(size_t size){
	if(running_thread() == NULL){
		// bail
		return 0;
	}
	while((grab_lock(&vus_lock)))
	// bugger someone else beat us too it
	print( "VMS: user lock taken\n");
	map_page((pointer)vusmap, running_proc()->vmc_page, WRITABLE | PRESENT);
	int i = 32;
	int t = 0;
	if(size <= 131072){
		while(vusmap[i] == 0xFFFFFFFF){
			i++;
		}
		while(vusmap[i] & (1 << (t))){
			t++;
		}
		print( "found [%i].%i\n",i,t);
		vunfree_upage(((pointer)i * 32 + t)*131072);
	}else{
		if(size <= 0x400000){
			while(vusmap[i] != 0x00){ // look for a 4meg block
				i++;
			}
			print( "found 4meg @ [%i]\n",i);
			vusmap[i] = 0xFFFFFFFF;
		}else if(size <= 0x800000){
			while(vusmap[i] != 0x00 || vusmap[i+1] != 0x00){ // look for an 8meg block
				i++;
			}
			print( "found 8meg @ [%i]\n",i);
			vusmap[i] = 0xFFFFFFFF;
			vusmap[i+1] = 0xFFFFFFFF;
		}else if(size <= 0xb00000){
			while(vusmap[i] != 0x00 || vusmap[i+1] != 0x00 || vusmap[i+2] != 0x00){ // look for a 12meg block
				i++;
			}
			print( "found 12meg @ [%i]\n",i);
			vusmap[i] = 0xFFFFFFFF;
			vusmap[i+1] = 0xFFFFFFFF;
			vusmap[i+2] = 0xFFFFFFFF;
		}else if(size <= 0x1000000){
			while(vusmap[i] != 0x00 || vusmap[i+1] != 0x00 || vusmap[i+2] != 0x00 || vusmap[i+3] != 0x00){ // look for a 16meg block
				i++;
			}
			print( "found 16meg @ [%i]\n",i);
			vusmap[i] = 0xFFFFFFFF;
			vusmap[i+1] = 0xFFFFFFFF;
			vusmap[i+2] = 0xFFFFFFFF;
			vusmap[i+3] = 0xFFFFFFFF;
		}
			
	}
	release_lock(&vus_lock);
	return (((pointer)i * 32 + t) * 131072);
}

bool vus_falloc(pointer start, size_t size){
	if(running_thread() == NULL){
		// bail
		return false;
	}
	while((grab_lock(&vus_lock)))
	// bugger someone else beat us too it
	print( "VMS: user lock taken\n");
	map_page((pointer)vusmap, running_proc()->vmc_page, WRITABLE | PRESENT);
	pointer i;
	for(i = start; i < (start + size); i+= 131072){
		vunfree_upage(i);
	}
	release_lock(&vus_lock);		
	return true;
}
pointer vus_alloc(size_t size){
	return vusalloc(size);
}

void vus_free(pointer address, size_t size){
	if(running_thread() == NULL){
		// bail
		return;
	}
	pointer i;
	while((grab_lock(&vus_lock)))
	// bugger someone else beat us too it
	print( "VMS: user lock taken\n");
	map_page((pointer)vusmap, running_proc()->vmc_page, WRITABLE | PRESENT);
	for(i = address; i < (address + size); i += 131072){
		vpage_ufree(i);
	}
	release_lock(&vus_lock);
}
