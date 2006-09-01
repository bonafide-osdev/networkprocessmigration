// Declare it as lock foo = initial_lock
typedef volatile unsigned int lock;
#define initial_lock 0

// grab_lock(&foo)
//bool grab_lock(lock * l);
bool test_and_set(int value, lock * l);
#define grab_lock(X) test_and_set(1, X)
// release_lock(&foo)
#define release_lock(X) test_and_set(0, X)
// lock_init(&foo)
#define lock_init(X) *(X) = initial_lock
static inline void delay(void) {
	int i;
	for (i = 0; i < 1000; i++) __asm__ volatile("nop");
}

// An atomic_t can be atomic incremented and so on.
// It has to be at least as big as a pointer.
typedef volatile unsigned int atomic_t;
typedef unsigned int atomic_r_t;
#define MAX_ATOMIC_T MAX_UNSIGNED

static inline void ** atomic_to_ptr(atomic_t * t) { return (void **)t; }
static inline atomic_t * ptr_to_atomic(void ** p) { return (atomic_t *)p; }

// Get the value of an atomic_t.
static inline atomic_r_t atomic_read(atomic_t * t) { return *t; }

// Set the value of an atomic_t.
static inline void atomic_write(atomic_t * t, unsigned val) { *t = val; }

// Increase the value of an atomic_t and return the original value.
static inline atomic_r_t atomic_add_old(atomic_t * t, unsigned val) {
	__asm__ volatile("lock xaddl %0, %1" : "=r"(val), "+m"(*t) : "0"(val) : "cc", "memory");
	return val;
}

// Increase the value of an atomic_t and return the new value.
static inline atomic_r_t atomic_add(atomic_t * t, unsigned val) {
	return atomic_add_old(t, val) + val;
}

static inline atomic_r_t atomic_inc(atomic_t * t) {
	return atomic_add(t, 1);
}

static inline atomic_r_t atomic_sub(atomic_t * t, unsigned val) {
	return atomic_add(t, (unsigned)(-(signed)val));
}

// Wait for a very small amount of time.
static inline void wait(void) {
	__asm__ volatile("pause");
}

// Atomically compare *dest with cmp. If they're equal,
// set *dest = src. Then return the old value of *dest.
// (this is 486-only)
static inline atomic_r_t compare_and_swap(atomic_t * dest, atomic_t cmp,
	atomic_t src)
{
	atomic_r_t result;
	// If *dest == cmp, we'll end up with cmp in eax,
	// which is the old value of dest.
	// If *dest != cmp, *dest will go into eax.
	__asm__ volatile("lock cmpxchgl %2, %1" : "=a"(result), "+m"(*dest) :
			"r"(src), "0"(cmp) : "cc", "memory");
	return result;
}

// Atomic counters.
// You can atomically increment the counter and get its value, so you
// can use it to get unique IDs.

// Get a new ID without checking for overflow
// (some things can handle the counter overflowing).
static inline atomic_r_t unchecked_new_id(atomic_t * c)
{
	return atomic_add_old(c, 1);
}

// Get a new ID and check for overflow.
// You should probably try to handle overflow instead of calling this
// if a user program could make the counter overflow in a reasonable time.
static inline atomic_r_t checked_new_id(atomic_t * c)
{
	atomic_t result = unchecked_new_id(c);
//	assert(result + 1 != 0, "Counter has overflowed");
	return result;
}

// Get a new ID, but don't use skip as an ID.
static inline atomic_r_t skip_new_id(atomic_t * c, atomic_t skip) {
	atomic_t result;
	do {
		result = unchecked_new_id(c);
	} while (result == skip);
	return result;
}
