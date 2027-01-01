//              ---- syscalls.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) syscalls_init(void){
	// we dont actualy do anything for init
	return true;
}

// Is there an array of caps there ? (or none)
static bool check_caps(pointer address, pointer count){
	return count == 0 || (count <= IPC_SIZE / sizeof(cap_id) && check_addr(address, count * sizeof(cap_id)));
}

// A thread that has to wait for a message does the same system call again once it's awake,
// with the same registers. ('again' says so: that's all that there is to remember)
static bool allowed(enum process_rights right){
	return (running_proc()->rights & right) != 0;
}

pointer syscall_do(pointer id, pointer a, pointer b, pointer c, pointer d, pointer e){
	bool again = running_thread()->again;
	running_thread()->again = false;
	switch(id){
		case 0: // balloc ( size )
			return vus_alloc(a);
			break;
		case 1: // bunalloc ( address , size )
			if( check_addr(a , b) ){
				return vus_free(a , b);
			} else {
				return false;
			}
			break;
		case 2: // palloc ( address , size , combining )
			return allowed(right_hardware) ? paging_grab_range( a , b , c == 1 ) : 0;
			break;
		case 3: // virt_copy ( src , dest , size );
			if( check_addr(a , c) && check_addr(b , c) ){
				return paging_copy_range( b , a , c );
			} else {
				return false;
			}
			break;
		case 4: // get_module_name ( index , name , name_length , module_size )
			if( allowed(right_modules) && check_addr(b , c) && check_addr(d , sizeof(size_t)) ){
				return module_details( a , b , c , d );
			} else {
				return false;
			}
			break;
		case 5: // map_module ( index , address , size );
			if( allowed(right_modules) && check_addr(b , c) ){
				return module_map( a , b , c );
			} else {
			 	return false;
			}
			break;
		case 6: // create_cap ( cap , caps , type );
			// (it can have to wait too, for another machine)
			if( again || (check_addr(b , sizeof(cap_id[2])) && c == ipc_cap_t && (a == 0 || check_cap(a , any_cap_t))) ){
				return cap_create_us( (cap_id) { a } , b , c , 0 );
			} else {
				return false;
			}
			break;
		case 7: // give_cap ( cap , donation );
			if( check_cap(a , any_cap_t) && check_cap(b , any_cap_t) ){
				return cap_move( (cap_id){ b }, (cap_id){ a } ).id;
			} else {
				return 0;
			}
			break;
		case 8: // cap_destoy ( cap );
			if( check_cap(a , any_cap_t) ){
				return cap_destroy( (cap_id){ a } );
			} else {
				return false;
			}
			break;
		case 9: // ipc_reply ( cap , message , size , transfer , transfer_max );
			if( check_addr(b , c) && check_caps(d , e) && check_cap(a , ipc_cap_t) ){
				return ipc_reply( (cap_id){ a } , b , c , (cap_id *)d , e );
			} else {
				return false;
			}
			break;
		case 10: // ipc_recv ( cap , message , size * 2 + block , transfer , transfer_max );
			if( check_addr(b , c >> 1) && check_caps(d , e) && check_addr(a , sizeof(cap_id)) ){
				return ipc_recv( (cap_id *)a , b , c >> 1 , (cap_id *)d , e , c & 1 );
			} else {
			 	return false;
			}
			break;
		case 11: // ipc_send ( cap , message , size , transfer , transfer_max );
			if( check_addr(b , c) && check_caps(d , e) && check_cap(a , ipc_cap_t) ){
				return ipc_send( (cap_id){ a } , b , c , (cap_id *)d , e , again );
			} else {
				return false;
			}
			break;
		case 12: // ipmm_create ( cap , caps , size );
			if( check_addr(b , sizeof(cap_id[2])) && (a == 0 || check_cap(a , any_cap_t)) ){
				return cap_create_us( (cap_id){ a } , b , ipmm_cap_t , c );
			} else {
				return false;
			}
			break;
		case 13: // ipmm_details( cap , addr , size , endian );
			if( check_cap(a , ipmm_cap_t) && check_addr(b , sizeof(pointer)) && check_addr(c , sizeof(size_t)) && check_addr(d , sizeof(u8)) ){
				return ipmm_details( (cap_id){ a } , b , c , d );
			} else {
				return false;
			}
			break;
		case 14: // ipmm_update ( cap );
			if( check_cap(a , ipmm_cap_t) ){
				return ipmm_update( (cap_id){ a } );
			} else {
				return false;
			}
			break;
		case 15: // thread_selfid (  );
			return running_thread()->id.id;
			break;
		case 16: // thread_create ( start , stack ); (either can be the end of something)
			if( check_addr(a , 1) && check_addr(b - 1 , 1) ){
				return thread_create( a , b ).id;
			} else {
				return false;
			}
			break;
		case 17: // thread_pause ( cap )
			if( check_cap(a , thread_cap_t) ){
				return thread_pause( (cap_id){ a } );
			} else {
				return false;
			}
			break;
		case 18: // thread_resume( cap )
			if( check_cap(a , thread_cap_t) ){
				return thread_resume( (cap_id){ a } );
			} else {
				return false;
			}
			break;
		case 19: // thread_sleep ( msec )
			return thread_sleep( a );
			break;
		case 20: // thread_destroy_self ()
			thread_delete_self();
			break;
		case 21: // thread_destroy( cap )
			if( check_cap(a , thread_cap_t) ){
				return thread_delete( (cap_id){ a } );
			} else {
				return false;
			}
			break;
		case 22: // yield ( )
			return yield();
			break;
		case 23: // create_process( force_local , machine_type , size );
			if( check_addr(b , c) ){
				return process_create( a , b , c , again ).id;
			} else {
				return false;
			}
			break;
		case 24: // process_map( cap , start , local , size , read_only );
			if( check_cap(a , process_cap_t) && check_addr(b , d) && check_addr(c , d) ){
				return process_map( (cap_id){ a } , b , c , d , e == 1 , again );
			} else {
				return false;
			}
			break;
		case 25: // process_thread_create( cap , start , stack );
			if( check_cap(a , process_cap_t) && check_addr(b , 1) && (c == 0 || check_addr(c - 1 , 1)) ){ // (it can get its own stack)
				return process_thread_create( (cap_id){ a } , b, c , again );
			} else {
				return false;
			}
			break;
		case 26: // grab_ioports( start , size );
			return allowed(right_hardware) && io_grab_ports( a , b );
			break;
		case 27: // release_ioports( start , size );
			return io_release_ports( a , b );
			break;
		case 28: // wait_irq( irq );
			return allowed(right_hardware) && wait_irq( a );
			break;
		case 29: // get_time( *time );
			if( check_addr(a , sizeof(time_t)) ){
				*(time_t *)a = get_time() + running_proc()->clock;
				return true;
			} else {
				return false;
			}
			break;
		case 30:; // set_description( 16 chars of it );
			union {
				u32 regs[4];
				char str[17];
			} description = { .regs = { a, b, c, d } };
			description.str[16] = '\0';
			set_description( running_proc() , description.str );
			return true;
			break;
		case 31: // set_thread_data( data );
			running_thread()->data = a;
			return true;
			break;
		case 32: // get_thread_data( );
			return running_thread()->data;
			break;
		case 33: // debug_char( c );
			debug_char((char)a);
			return true;
			break;
		case 34: // net_connect( );
			return allowed(right_machines) ? net_connect().id : 0;
			break;
		case 35: // net_machine_up( machine , name , our_name );
			return net_machine_up( a , b , c ).id;
			break;
		case 36: // net_machine_gone( machine );
			return net_machine_gone( a );
			break;
		case 37: // net_recv( machine , data , size );
			return check_addr(b , c) && net_recv( a , b , c );
			break;
		case 38: // process_destroy( cap );
			return check_cap(a , process_cap_t) && process_destroy( (cap_id){ a } );
			break;
		case 39: // process_exit( );
			process_kill( running_proc() );
			break;
		case 40: // process_move( cap , machine ); (cap can be 0)
			return (again || a == 0 || check_cap(a , process_cap_t)) ? process_move( (cap_id){ a } , b , again ) : move_failed;
			break;
		case 41: // memory_unused( );
			return phys_unused();
			break;
		case 42: // irq_message( irq , message );
			return allowed(right_hardware) && check_addr(b , sizeof(struct irq_msg)) && irq_message( a , (struct irq_msg *)b );
			break;
		case 43: // process_allow( cap , rights );
			return check_cap(a , process_cap_t) && process_allow( (cap_id){ a } , b );
			break;
		case 44: // random_bytes( to , size );
			return b <= RANDOM_MAX && check_addr(a , b) && random_bytes( (u8 *)a , b );
			break;
		default: 
			debug_printf("DIDNT understand %i\n",id);
			return false;
			break;
	}
	return false;
}
