/* What tools/rec.py finds for one game when it is built is found here at the start: engine/any/game.c */
extern unsigned g_libEntry, g_libLba, g_libStack, g_libFrom, g_libTo, g_libA[4];
#define LIB_ID "this program was made for"
#define LIB_ENTRY g_libEntry
#define LIB_EXELBA ((int)g_libLba)
#define LIB_STACK g_libStack
#define LIB_HWFROM g_libFrom
#define LIB_HWTO g_libTo
#define LIB_GEnv g_libA[0]
#define LIB_SsSeqCalledTbyT g_libA[1]
#define LIB__spu_rev_startaddr g_libA[2]
#define LIB__spu_tsa g_libA[3]
