#ifndef __MT6765_H
#define __MT6765_H

#define CFG_SYS_INIT_RAM_ADDR	0x48700000
#define CFG_SYS_INIT_RAM_SIZE	0x80000

#define CFG_EXTRA_ENV_SETTINGS \
	"stdin=serial,mtk-mt6765-kpd\0" \
	"stdout=serial\0" \
	"stderr=serial\0" \

#endif
