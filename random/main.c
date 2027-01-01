//              ---- random/main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2027 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// Random numbers that are fit for keys. What can't be guessed is exactly when devices interrupt: the processor's counter
// goes up billions of times a second, and a disk, a network or someone typing doesn't keep time with it. The times go into
// a pool, by way of a hash, and nothing is given out until there has been enough of that. Each of a processor's own random
// numbers (rdrand) goes in too, if it has them. (MM has this file as well)

#include "bfos-all.h"

// (there's only one processor, and it isn't interrupted in the kernel)
#define lock_grab(l) (void)(l)
#define lock_release(l) (void)(l)

#define HASH_SIZE 32
#define BLOCK_SIZE 64
#define ENOUGH 256 // bits that couldn't have been guessed, before anything's given out (and before more are used)
#define SOURCES 256
// How different the time between two interrupts has to be from the time between the two before, to count: a device can
// have a clock of its own, which makes them nearly the same. So does how long it was since the clock's last tick, as a
// driver can wait for one of those before it uses its device. Then it's EACH bits, when there are probably several more
#define DIFFERENT 1024
#define EACH 2

// ---- SHA-256 (FIPS 180-4) ----

static const u32 round_numbers[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

struct hash {
	u32 state[8];
	u8 block[BLOCK_SIZE];
	u64 size;
};

static void hash_start(struct hash *h){
	static const u32 start[8] = {
		0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
	};
	for(size_t i = 0; i < 8; i++) h->state[i] = start[i];
	h->size = 0;
}

static u32 turn(u32 x, int by){
	return (x >> by) | (x << (32 - by));
}

static void hash_block(struct hash *h){
	u32 w[64], s[8];
	for(size_t i = 0; i < 16; i++){
		const u8 *b = &h->block[i * 4];
		w[i] = (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3];
	}
	for(size_t i = 16; i < 64; i++){
		const u32 a = turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ (w[i - 15] >> 3);
		const u32 b = turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + a + w[i - 7] + b;
	}
	for(size_t i = 0; i < 8; i++) s[i] = h->state[i];
	for(size_t i = 0; i < 64; i++){
		const u32 a = s[7] + (turn(s[4], 6) ^ turn(s[4], 11) ^ turn(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6]))
			+ round_numbers[i] + w[i];
		const u32 b = (turn(s[0], 2) ^ turn(s[0], 13) ^ turn(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		for(size_t n = 7; n > 0; n--) s[n] = s[n - 1];
		s[4] += a;
		s[0] = a + b;
	}
	for(size_t i = 0; i < 8; i++) h->state[i] += s[i];
}

static void hash_add(struct hash *h, const void *data, size_t size){
	for(size_t i = 0; i < size; i++){
		h->block[h->size++ % BLOCK_SIZE] = ((const u8 *)data)[i];
		if(h->size % BLOCK_SIZE == 0) hash_block(h);
	}
}

static void hash_finish(struct hash *h, u8 to[HASH_SIZE]){
	const u64 bits = h->size * 8;
	u8 length[8];
	for(size_t i = 0; i < 8; i++) length[i] = bits >> (56 - 8 * i);
	hash_add(h, "\x80", 1);
	while(h->size % BLOCK_SIZE != BLOCK_SIZE - sizeof(length)) hash_add(h, "", 1);
	hash_add(h, length, sizeof(length));
	for(size_t i = 0; i < HASH_SIZE; i++) to[i] = h->state[i / 4] >> (24 - 8 * (i % 4));
}

// ---- The pool ----

static lock random_lock;
static struct hash pool;
static u8 key[HASH_SIZE]; // what the numbers are made from
static u32 pool_bits; // in the pool, and not in the key yet
static bool ready; // the key has had enough
static u64 given; // how many times there have been some
static struct {
	u64 last, between, after; // (after: after a tick)
	u32 seen;
} sources[SOURCES];
static u64 tick_at, tick_length; // (0: there haven't been two)

void random_init(void){
	lock_init(&random_lock);
	hash_start(&pool);
	pool_bits = 0;
}

void random_tick(u64 time){
	lock_grab(&random_lock);
	tick_length = (tick_at != 0) ? time - tick_at : 0;
	tick_at = time;
	lock_release(&random_lock);
}

static u64 apart(u64 a, u64 b){
	return (a > b) ? a - b : b - a;
}

void random_event(u8 source, u64 time){
	lock_grab(&random_lock);
	hash_add(&pool, &source, sizeof(source));
	hash_add(&pool, &time, sizeof(time));
	const u64 between = time - sources[source].last, after = time - tick_at;
	const u64 change = apart(between, sources[source].between);
	u64 moved = apart(after, sources[source].after);
	if(moved < tick_length && tick_length - moved < moved) moved = tick_length - moved; // (just before one is near just after)
	sources[source].last = time;
	sources[source].between = between;
	sources[source].after = after;
	if(sources[source].seen < 2){ // (there isn't a time before to compare it with)
		sources[source].seen++;
	}else if(tick_length != 0 && change >= DIFFERENT && moved >= DIFFERENT && pool_bits < ENOUGH){
		pool_bits += EACH;
	}
	lock_release(&random_lock);
}

void random_add(const void *data, size_t size, u32 bits){
	lock_grab(&random_lock);
	hash_add(&pool, data, size);
	pool_bits = (bits < ENOUGH - pool_bits) ? pool_bits + bits : ENOUGH;
	lock_release(&random_lock);
}

// A hash of the key and some other things. which: so that no two uses of a key can be the same
static void from_key(u8 which, u64 number, u8 to[HASH_SIZE]){
	struct hash h;
	hash_start(&h);
	hash_add(&h, &which, sizeof(which));
	hash_add(&h, key, sizeof(key));
	hash_add(&h, &number, sizeof(number));
	hash_finish(&h, to);
}

// (all of what's in the pool at once: if someone knew the key, they could guess a few bits at a time)
static void use_pool(void){
	u8 from[HASH_SIZE];
	struct hash h;
	hash_finish(&pool, from);
	hash_start(&h);
	hash_add(&h, "\x03", 1);
	hash_add(&h, key, sizeof(key));
	hash_add(&h, from, sizeof(from));
	hash_finish(&h, key);
	hash_start(&pool);
	hash_add(&pool, from, sizeof(from));
	pool_bits = 0;
	ready = true;
}

bool random_bytes(u8 *to, size_t size){
	u8 some[RANDOM_MAX + HASH_SIZE], next[HASH_SIZE];
	if(size > RANDOM_MAX) return false;
	lock_grab(&random_lock);
	if(pool_bits >= ENOUGH) use_pool();
	const bool can = ready;
	for(size_t at = 0; can && at < size; at += HASH_SIZE) from_key(1, given++, some + at);
	if(can){ // (so that what's been given out can't be worked out from what's in memory later)
		from_key(2, given++, next);
		for(size_t i = 0; i < HASH_SIZE; i++) key[i] = next[i];
	}
	lock_release(&random_lock);
	// (not until now, as it's a program's memory, and another of its threads could be letting go of that)
	for(size_t i = 0; can && i < size; i++) to[i] = some[i];
	return can;
}
