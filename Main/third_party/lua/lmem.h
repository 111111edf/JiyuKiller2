/*
** $Id: lmem.h $
** Interface to Memory Manager
** See Copyright Notice in lua.h
*/

#ifndef lmeh
#define lmeh


#include <stddef.h>

#include "llimits.h"
#include "lua.h"


#define luaerror(L)	luaD_throw(L, LUA_ERRMEM)


/*
** This macro tests whether it is safe to multiply 'n' by the size of
** type 't' without overflows. Because 'e' is always constant, it avoids
** the runtime division MAX_SIZET/(e).
** (The macro is somewhat complex to avoid warnings:  The 'sizeof'
** comparison avoids a runtime comparison when overflow cannot occur.
** The compiler should be able to optimize the real test by itself, but
** when it does it, it may give a warning about "comparison is always
** false due to limited range of data type"; the +1 tricks the compiler,
** avoiding this warning but also this optimization.)
*/
#define luatestsize(n,e)  \
	(sizeof(n) >= sizeof(size_t) && cast_sizet((n)) + 1 > MAX_SIZET/(e))

#define luachecksize(L,n,e)  \
	(luatestsize(n,e) ? luatoobig(L) : cast_void(0))


/*
** Computes the minimum between 'n' and 'MAX_SIZET/sizeof(t)', so that
** the result is not larger than 'n' and cannot overflow a 'size_t'
** when multiplied by the size of type 't'. (Assumes that 'n' is an
** 'int' and that 'int' is not larger than 'size_t'.)
*/
#define lualimitN(n,t)  \
  ((cast_sizet(n) <= MAX_SIZET/sizeof(t)) ? (n) :  \
     cast_int((MAX_SIZET/sizeof(t))))


/*
** Arrays of chars do not need any test
*/
#define luareallocvchar(L,b,on,n)  \
  cast_charp(luasaferealloc_(L, (b), (on)*sizeof(char), (n)*sizeof(char)))

#define luafreemem(L, b, s)	luafree_(L, (b), (s))
#define luafree(L, b)		luafree_(L, (b), sizeof(*(b)))
#define luafreearray(L, b, n)   luafree_(L, (b), (n)*sizeof(*(b)))

#define luanew(L,t)		cast(t*, luamalloc_(L, sizeof(t), 0))
#define luanewvector(L,n,t)  \
	cast(t*, luamalloc_(L, cast_sizet(n)*sizeof(t), 0))
#define luanewvectorchecked(L,n,t) \
  (luachecksize(L,n,sizeof(t)), luanewvector(L,n,t))

#define luanewobject(L,tag,s)	luamalloc_(L, (s), tag)

#define luanewblock(L, size)	luanewvector(L, size, char)

#define luagrowvector(L,v,nelems,size,t,limit,e) \
	((v)=cast(t *, luagrowaux_(L,v,nelems,&(size),sizeof(t), \
                         lualimitN(limit,t),e)))

#define luareallocvector(L, v,oldn,n,t) \
   (cast(t *, luarealloc_(L, v, cast_sizet(oldn) * sizeof(t), \
                                  cast_sizet(n) * sizeof(t))))

#define luashrinkvector(L,v,size,fs,t) \
   ((v)=cast(t *, luashrinkvector_(L, v, &(size), fs, sizeof(t))))

LUAI_FUNC l_noret luatoobig (lua_State *L);

/* not to be called directly */
LUAI_FUNC void *luarealloc_ (lua_State *L, void *block, size_t oldsize,
                                                          size_t size);
LUAI_FUNC void *luasaferealloc_ (lua_State *L, void *block, size_t oldsize,
                                                              size_t size);
LUAI_FUNC void luafree_ (lua_State *L, void *block, size_t osize);
LUAI_FUNC void *luagrowaux_ (lua_State *L, void *block, int nelems,
                               int *size, unsigned size_elem, int limit,
                               const char *what);
LUAI_FUNC void *luashrinkvector_ (lua_State *L, void *block, int *nelem,
                                    int final_n, unsigned size_elem);
LUAI_FUNC void *luamalloc_ (lua_State *L, size_t size, int tag);

#endif

