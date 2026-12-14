/*
 * Copyright (C) 2010, Panasonic Corporation.
 *                       All Rights Reserved.
 *
 */

#define INTERMEM_CONFIG_NUM	ARRAY_SIZE( intermem_configuration )

typedef struct _INTERMEM_GROUP{
	const INTERMEM_CONFIG* nodeConfig;	/*_ グループの設定 _*/
	u8*		topAddress;					/*_ グループで扱うメモリの先頭アドレス(CPU用) _*/
	u8*		topAddress_dma;				/*_ グループで扱うメモリの先頭アドレス(DMA用) _*/
	u8*		bottomAddress;				/*_ グループで扱うメモリの最後尾アドレス(CPU用) _*/
	
	int		waitingNum;					/*_ 仕事待ちノードの数 _*/
	int*	waitingStack;				/*_ 仕事待ちスタック _*/
	
	u8*		workingCheckTable;			/*_ 仕事中管理テーブル _*/
} INTERMEM_GROUP;

typedef struct _INTERMEM_TOP{
	INTERMEM_GROUP	groups[INTERMEM_CONFIG_NUM];	/*_ グループの実体 _*/
	u8*				topAddress;						/*_ INTERMEM内の先頭アドレス(CPU用) _*/
	spinlock_t		lock;
} INTERMEM_TOP;

#define INTERMEM_LOCK( EHCI )										\
	{	unsigned long lockflags;									\
		spin_lock_irqsave( &(EHCI)->intermem->lock, lockflags );

#define INTERMEM_UNLOCK( EHCI )											\
		spin_unlock_irqrestore( &(EHCI)->intermem->lock, lockflags );	\
	}


/*_ グループを解放する _*/
static inline void freeGroups( INTERMEM_GROUP* gr )
{
	int i;
	
	if( !gr ) return;
	
	for( i=0 ; i < INTERMEM_CONFIG_NUM ; i++ ){
		if( gr[i].waitingStack )		kfree( gr[i].waitingStack );
		if( gr[i].workingCheckTable )	kfree( gr[i].workingCheckTable );
	}
}

/*_ プールを開放する _*/
static void usbh_sharemem_finish( struct ehci_hcd *ehci )
{
	INTERMEM_TOP* top;
	
	top = ehci->intermem;
	if( !top ) return;
	ehci->intermem = NULL;
	
/*_ @LINUXHOST:V0302nx[11/11/11] IOREMAPをコンフィグで選択できるように変更 _*/
#ifdef CONFIG_USB_PANASONIC_EHCI_IOREMAP
	iounmap( top->topAddress );
#endif
	freeGroups( top->groups );
	kfree( top );
}


/*_ グループを確保する _*/
static inline int allocateGroups( INTERMEM_GROUP* gr, u8* address, u8* dma )
{
	size_t usedBufferSize;
	int i, j, num;
	
	usedBufferSize = 0;
	
	for( i=0 ; i < INTERMEM_CONFIG_NUM ; i++, gr++ ){
		gr->nodeConfig = &intermem_configuration[i];
		num = gr->nodeConfig->num;
		gr->topAddress =		address	+ usedBufferSize;
		gr->topAddress_dma =	dma		+ usedBufferSize;
		usedBufferSize +=		num * gr->nodeConfig->size;
		gr->bottomAddress =		address	+ usedBufferSize -1;
		if( INTERMEM_SIZE < usedBufferSize )
			return -1;
		
		gr->waitingStack = kzalloc( sizeof(int) * num, GFP_ATOMIC );
		if( !gr->waitingStack ) return -1;
		
		gr->workingCheckTable = kzalloc( sizeof(u8) * num, GFP_ATOMIC );
		if( !gr->workingCheckTable ) return -1;
		
		/*_ 初期Queを設定 _*/
		gr->waitingNum = num;
		for( j=0 ; j < num ; j++ ) gr->waitingStack[j] = num -j -1;
	}
	return 0;
}

/*_ プールを確保し、初期化を行う _*/
static int usbh_sharemem_init( struct ehci_hcd *ehci )
{
	u8* address;
	u8* dma;
	
	assert( ehci->intermem == NULL );
	ehci->intermem = kzalloc( sizeof(INTERMEM_TOP), GFP_ATOMIC );
	if( !ehci->intermem ) return -1;
	spin_lock_init( &ehci->intermem->lock );
	dma = address = (u8*)( (u32)ehci_to_hcd(ehci)->rsrc_start ) + INTERMEM_OFFSET;	/*_ 64ビットから直接キャストするとワーニング _*/

/*_ @LINUXHOST:V0302nx[11/11/11] IOREMAPをコンフィグで選択できるように変更 _*/
#ifdef CONFIG_USB_PANASONIC_EHCI_IOREMAP
	address = ioremap_nocache( (resource_size_t)address, INTERMEM_SIZE );
	assert( address != NULL );
#endif
	memset( address, 0x00, INTERMEM_SIZE );
	ehci->intermem->topAddress = address;
	
	if( allocateGroups( ehci->intermem->groups, address, dma ) ){
		printk( "%s: allocateGroups fail.\n", __FUNCTION__ );
		usbh_sharemem_finish( ehci );
		return -1;
	}
	
	return 0;
}


/*_  サイズを指定して、適したグループを取得する。 _*/
static inline INTERMEM_GROUP* getSuitableGroupFromSize( INTERMEM_TOP* top, size_t size )
{
	int i;
	INTERMEM_GROUP* gr;
	
	if( top == NULL ) return NULL;
	
	for( i = INTERMEM_CONFIG_NUM-1 ; 0 <= i ; i-- ){	/*_ 1024のバッファを上に持っていくために、逆から探す _*/
		gr = &top->groups[i];
		if( gr->waitingNum != 0 && size <= gr->nodeConfig->size ) return gr;
	}
	return NULL;
}

/*_  プールからメモリを確保する _*/
static void* usbh_malloc_share( struct ehci_hcd *ehci, size_t size, dma_addr_t* dma )
{
	int index, offset;
	INTERMEM_GROUP* gr;
	void* ret;
	
	ret = NULL;
	
	INTERMEM_LOCK( ehci );
	gr = getSuitableGroupFromSize( ehci->intermem, size );
	if( gr ){
		index = gr->waitingStack[ gr->waitingNum -1 ];	/*_ 仕事待ちスタックからノードを取得 _*/
		gr->waitingNum--;								/*_ 仕事待ち人数減少 _*/
		assert( gr->workingCheckTable[ index ] == 0 );	/*_ 既に仕事をしているとおかしい _*/
		gr->workingCheckTable[index] = 1;				/*_ 仕事中をセット _*/
		
		offset = gr->nodeConfig->size * index;			/*_ ノードの番号とノードのサイズから、グループ内のオフセットを計算する _*/
		ret = (void*) ( gr->topAddress + offset );		/*_ グループの先頭アドレスとグループ内のオフセットを足し、ノードに対応するアドレスを計算する _*/
		if( dma ) *dma = (dma_addr_t) ( gr->topAddress_dma + offset );	/*_ DMAアドレスも同様の計算 _*/
	}
	INTERMEM_UNLOCK( ehci );
	
/*_ printk("%s:size=%u, ret=%p, dma=%08x\n", __FUNCTION__, size, ret, (dma==NULL)?NULL:*dma ); _*/
	return ret;
}


/*_  指定アドレスを含んでいるグループを返す _*/
static inline INTERMEM_GROUP* getGroupFromAddress( INTERMEM_TOP* top, void* ptr )
{
	int i;
	INTERMEM_GROUP* gr;
	
	if( top == NULL ) return NULL;
	
	for( i = INTERMEM_CONFIG_NUM-1 ; 0 <= i ; i-- ){	/*_ 1024のバッファを上に持っていくために、逆から探す _*/
		gr = &top->groups[i];
		if( gr->topAddress <= (u8*)ptr && (u8*)ptr <= gr->bottomAddress ) return gr;
	}
	return NULL;
}

/*_  usbh_malloc_shareで確保したメモリを開放する _*/
static void usbh_free_share( struct ehci_hcd *ehci, void* ptr )
{
	int index, offset;
	INTERMEM_GROUP* gr;
	
	INTERMEM_LOCK( ehci );
	gr = getGroupFromAddress( ehci->intermem, ptr );
	if( gr ){
		offset = ( (u8*)ptr - gr->topAddress );		/*_ グループ内オフセット _*/
		index  = offset / gr->nodeConfig->size;		/*_ グループ内オフセットとノードのサイズから、インデックスを計算する _*/
		assert( gr->workingCheckTable[index] );		/*_ 仕事をしていない状態でここに来るのはおかしい _*/
		
		gr->workingCheckTable[ index ] = 0;			/*_ 仕事完了を記録 _*/
		gr->waitingStack[ gr->waitingNum ] = index;	/*_ ノードを仕事待ちスタックに戻す _*/
		gr->waitingNum++;							/*_ 仕事待ち人数増加 _*/
	}
	INTERMEM_UNLOCK( ehci );
}

