/**
 **************************************************************************************
 *                Copyright(c) 2015 Wuhan Runjet, All rights reserved.
 **************************************************************************************
 * @file     rjgt102_security.h
 * @author   Wuhan Runjet software and test team
 * @date     04-Feb-2015
 * @version  V1.00
 * @brief    版保芯片安全访问功能声明
 **************************************************************************************
 *
 */
#ifndef __RJGT102_SECURITY_H__
#define	__RJGT102_SECURITY_H__

#ifdef __cplusplus
 extern "C" {
#endif 
	 
#include "typedef.h"
#include "rjgt102_cmd.h"
#include "rjgt102_sha256.h"

/**@brief 安全上下文结构
 */
typedef struct
{
    uint8_t SrcPage;
    uint8_t DstPage;
    uint8_t *pKeyBuf;
    uint8_t *pPageBuf;
    uint8_t *pUsidBuf;
} SecurityContext_t;



/**@brief 函数声明
 */ 
uint8_t RJGT102_SecurityInit(void);
uint8_t RJGT102_SecurityCertificate(const SecurityContext_t *pSecurityCtx);
uint8_t RJGT102_SecurityRead(const SecurityContext_t *pSecurityCtx, uint8_t *pPageBuf, uint8_t len);
uint8_t RJGT102_SecurityWrite(const SecurityContext_t *pSecurityCtx, const uint8_t *pPageBuf);
uint8_t RJGT102_SecurityUpdateKey(const SecurityContext_t *pSecurityCtx, uint8_t *pNewKeyBuf);

	 
#ifdef __cplusplus
}
#endif

#endif /* end of __RJGT102_SECURITY_H__ */

