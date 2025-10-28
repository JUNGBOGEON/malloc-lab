/*
 * mm-naive.c - The fastest, least memory-efficient malloc package.
 *
 * In this naive approach, a block is allocated by simply incrementing
 * the brk pointer.  A block is pure payload. There are no headers or
 * footers.  Blocks are never coalesced or reused. Realloc is
 * implemented directly using mm_malloc and mm_free.
 *
 * NOTE TO STUDENTS: Replace this header comment with your own header
 * comment that gives a high level description of your solution.
 */
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <string.h>

#include "mm.h"
#include "memlib.h"

static char *heap_listp = NULL;  // 프롤로그 payload를 가리키는 기준 포인터
static void *extend_heap(size_t words);
static void *coalesce(void *bp);
static void *find_fit(size_t asize);
static void  place(void *bp, size_t asize);
/*********************************************************
 * NOTE TO STUDENTS: Before you do anything else, please
 * provide your team information in the following struct.
 ********************************************************/
team_t team = {
    /* Team name */
    "ateam",
    /* First member's full name */
    "Harry Bovik",
    /* First member's email address */
    "bovik@cs.cmu.edu",
    /* Second member's full name (leave blank if none) */
    "",
    /* Second member's email address (leave blank if none) */
    ""};

/* single word (4) or double word (8) alignment */
#define ALIGNMENT 8

/* rounds up to the nearest multiple of ALIGNMENT */
#define ALIGN(size) (((size) + (ALIGNMENT - 1)) & ~0x7)

#define SIZE_T_SIZE (ALIGN(sizeof(size_t)))

#define WSIZE 4 // "워드 크기" = 헤더/풋터에 쓰는 단위인데 보통 4바이트(32비트) 를 줌
#define DSIZE 8 // "더블 워드" = 정렬 단위
#define CHUNKSIZE (1<<12) // 힙 확장할 때 한 번에 늘리는 크기. 여기선 1<<2 = 4096 바이트
#define MAX(x, y) ((x) > (y)? (x) : (y)) // 말 그대로 큰 값 선택
#define PACK(size, alloc) ((size) | (alloc)) // 헤더/풋터에 저장할 값을 만듦, 상위 비트들에 블록 size(8의 배수)

#define GET(p) (*(unsigned int *)(p))
#define PUT(p, val) (*(unsigned int *)(p) = (val))

#define GET_SIZE(p) (GET(p) & ~0x7)
// 하위 3비트 제거(~0x7) -> 블록 전체 크기(헤더 + 풋터 + payload)
// 하위 3비트는 플래그로 사용 / alloc(1)

#define GET_ALLOC(p) (GET(p) & 0x1)
// 하위 1비트 확인 -> 할당 여부 (1=allocated, 0=free)

#define HDRP(bp) ((char *)(bp) - WSIZE)
// bp(block pointer)는 payload 시작 주소를 가리킨다고 가정
// HDRP(bp) payload 바로 앞이 헤더이므로 bp - 4 (WSIZE)로 헤더 주소

#define FTRP(bp) ((char *)(bp) + GET_SIZE(HDRP(bp)) - DSIZE)
// 풋터는 블록 끝의 위치
// 블록 크기 size = GET_SIZE(HDRP(bp)) 라면
// 블록 시작 (=HDRP) + size - DSIZE 가 푸터 주소가됨

#define NEXT_BLKP(bp) ((char *)(bp) + GET_SIZE(((char *)(bp) - WSIZE)))
// NEXT_BLKP(bp)
// 현재 블록의 헤더에서 size 를 읽어 그만큼 앞으로 건너뛰면 다음 블록의 bp
// (bp - WSIZE) 는 현재 헤더 주소

#define PREV_BLKP(bp) ((char *)(bp) - GET_SIZE(((char *)(bp) - DSIZE)))
// 이전 블록의 풋터에서 size 를 읽어 뒤로 이동하면 이전 블록의 bp
// bp - DSIZE 는 현재 블록의 풋터 주소가 아니라
// 현재 블록 헤더의 바로 앞 워드(=이전 블록의 풋터) 를 가리키게 하기 위한 관습적 트릭
// 그래야 (bp - 8) = (헤더 주소) - 4 = 직전 블록의 풋터에 정확히 도달

/*
 * mm_init - initialize the malloc package.
 */
int mm_init(void) {
    if ((heap_listp = mem_sbrk(4*WSIZE)) == (void*)-1) return -1;
    PUT(heap_listp, 0);                                // padding
    PUT(heap_listp + (1*WSIZE), PACK(DSIZE, 1));       // prologue header
    PUT(heap_listp + (2*WSIZE), PACK(DSIZE, 1));       // prologue footer
    PUT(heap_listp + (3*WSIZE), PACK(0, 1));           // epilogue header
    heap_listp += (2*WSIZE);

    if (extend_heap(CHUNKSIZE/WSIZE) == NULL) return -1;
    return 0;
}

/*
 * mm_malloc - Allocate a block by incrementing the brk pointer.
 *     Always allocate a block whose size is a multiple of the alignment.
 */
void *mm_malloc(size_t size)
{
    // int newsize = ALIGN(size + SIZE_T_SIZE);
    // void *p = mem_sbrk(newsize);
    // if (p == (void *)-1)
    //     return NULL;
    // else
    // {
    //     *(size_t *)p = size;
    //     return (void *)((char *)p + SIZE_T_SIZE);
    // }

    size_t asize;
    size_t extendsize;
    char *bp;

    if (size == 0)
        return NULL;

    if (size <= DSIZE)
        asize = 2*DSIZE;
    else
        asize = DSIZE * ((size + (DSIZE) + (DSIZE-1)) / DSIZE);

    if ((bp = find_fit(asize)) != NULL) {
        place(bp, asize);
        return bp;
    }

    extendsize = MAX(asize, CHUNKSIZE);
    if ((bp = extend_heap(extendsize/WSIZE)) == NULL)
        return NULL;
    place(bp, asize);
    return bp;
}

/*
 * mm_free - Freeing a block does nothing.
 */
void mm_free(void *bp)
{
    size_t size = GET_SIZE(HDRP(bp));
    PUT(HDRP(bp), PACK(size, 0));
    PUT(FTRP(bp), PACK(size, 0));
    coalesce(bp);
}

/*
 * mm_realloc - Implemented simply in terms of mm_malloc and mm_free
 */
void *mm_realloc(void *ptr, size_t size)
{
    void *oldptr = ptr;
    void *newptr;
    size_t copySize;

    newptr = mm_malloc(size);
    if (newptr == NULL)
        return NULL;
    copySize = *(size_t *)((char *)oldptr - SIZE_T_SIZE);
    if (size < copySize)
        copySize = size;
    memcpy(newptr, oldptr, copySize);
    mm_free(oldptr);
    return newptr;
}

static void *coalesce(void *bp)
{
    size_t prev_alloc = GET_ALLOC(FTRP(PREV_BLKP(bp)));   // prologue는 alloc=1
    size_t next_alloc = GET_ALLOC(HDRP(NEXT_BLKP(bp)));
    size_t size = GET_SIZE(HDRP(bp));

    if (prev_alloc && next_alloc) {                // 1) 둘 다 할당
        return bp;
    } else if (prev_alloc && !next_alloc) {        // 2) 다음만 free
        size += GET_SIZE(HDRP(NEXT_BLKP(bp)));
        PUT(HDRP(bp), PACK(size, 0));
        PUT(FTRP(bp), PACK(size, 0));
        return bp;
    } else if (!prev_alloc && next_alloc) {        // 3) 이전만 free
        size += GET_SIZE(HDRP(PREV_BLKP(bp)));
        PUT(FTRP(bp), PACK(size, 0));
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));
        return PREV_BLKP(bp);
    } else {                                       // 4) 양쪽 모두 free
        size += GET_SIZE(HDRP(PREV_BLKP(bp))) + GET_SIZE(HDRP(NEXT_BLKP(bp)));
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));
        PUT(FTRP(NEXT_BLKP(bp)), PACK(size, 0));
        return PREV_BLKP(bp);
    }
}

/* ---- extend_heap: 힙을 words(워드수)만큼 확장하고 free 블록으로 초기화 ---- */
static void *extend_heap(size_t words)
{
    size_t size;
    void *bp;

    /* 더블워드 정렬 맞추기(짝수 워드) */
    size = (words % 2) ? (words + 1) * WSIZE : words * WSIZE;

    bp = mem_sbrk((int)size);
    if ((long)bp == -1)
        return NULL;

    /* 새 free 블록 헤더/풋터 + 새 에필로그 */
    PUT(HDRP(bp), PACK(size, 0));
    PUT(FTRP(bp), PACK(size, 0));
    PUT(HDRP(NEXT_BLKP(bp)), PACK(0, 1));

    return coalesce(bp);
}

static void *find_fit(size_t asize)
{
    void *bp;

    /* heap_listp는 prologue payload를 가리킴 */
    for (bp = heap_listp; GET_SIZE(HDRP(bp)) > 0; bp = NEXT_BLKP(bp)) {
        if (!GET_ALLOC(HDRP(bp)) && (asize <= GET_SIZE(HDRP(bp)))) {
            return bp;
        }
    }
    return NULL; /* 못 찾음 */
}

static void place(void *bp, size_t asize)
{
    size_t csize = GET_SIZE(HDRP(bp));  // 현재 가용 블록 크기

    if ((csize - asize) >= (2 * DSIZE)) {   // 분할 가능한 최소 잔여: 16B
        /* 앞쪽을 할당, 뒤쪽을 free로 분할 */
        PUT(HDRP(bp), PACK(asize, 1));
        PUT(FTRP(bp), PACK(asize, 1));
        bp = NEXT_BLKP(bp);
        PUT(HDRP(bp), PACK(csize - asize, 0));
        PUT(FTRP(bp), PACK(csize - asize, 0));
    } else {
        /* 그냥 통째로 할당 */
        PUT(HDRP(bp), PACK(csize, 1));
        PUT(FTRP(bp), PACK(csize, 1));
    }
}