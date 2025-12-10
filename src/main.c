/*
*   Copyright 2021 NXP
*
*   NXP Confidential and Proprietary. This software is owned or controlled by NXP and may only be used strictly
*   in accordance with the applicable license terms.  By expressly accepting
*   such terms or by downloading, installing, activating and/or otherwise using
*   the software, you are agreeing that you have read, and that you agree to
*   comply with and are bound by, such license terms.  If you do not agree to
*   be bound by the applicable license terms, then you may not retain,
*   install, activate or otherwise use the software.
*
*   This file contains sample code only. It is not part of the production code deliverables.
*/

/**
*   @file main.c
*
*   @addtogroup main_module main module documentation
*   @{
*/

/* User includes */
#include "Lpuart_Uart_Ip.h"
#include "Flexio_Uart_Ip.h"
#include "Lpuart_Uart_Ip_Irq.h"
#include "Flexio_Uart_Ip_Irq.h"
#include "Flexio_Mcl_Ip.h"
#include "Clock_Ip.h"
#include "IntCtrl_Ip.h"
#include "Port_Ci_Port_Ip.h"
#include "check_example.h"
#include "string.h"
#include "bmi270.h"
#include "bmi2.h"
#include "Lpi2c_Ip.h"

/* Welcome messages displayed at the console */
#define WELCOME_MSG_1 "Hello, This message is sent via Uart GK7979!\r\n"
#define WELCOME_MSG_2 "Have a nice day!\r\n"

/* Error message displayed at the console, in case data is received erroneously */
#define ERROR_MSG "An error occurred! The application will stop!\r\n"

/* Length of the message to be received from the console */
#define MSG_LEN  50U

/* Define channel */
#define UART_LPUART_INTERNAL_CHANNEL  0
#define UART_FLEXIO_RX_CHANNEL  0
#define UART_FLEXIO_TX_CHANNEL  1

#define BMI270_ADDR 0x68
#define TRANSFER_SIZE 8U

uint8 txBuffer[TRANSFER_SIZE] = {0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7};

volatile int i2c_init_status = 0;

volatile int exit_code = 0;


/* Define enum which module is receiver */
typedef enum
{
    LPUART_RECEIVER = 0,
    FLEXIO_RECEIVER = 1

} Receiver_Module_Type;

boolean User_Str_Cmp(const uint8 * pBuffer1, const uint8 * pBuffer2, const uint32 length)
{
    uint32 idx = 0;
    for (idx = 0; idx < length; idx++)
    {
        if(pBuffer1[idx] != pBuffer2[idx])
        {
            return FALSE;
        }
    }
    return TRUE;
}

boolean Send_Data(Receiver_Module_Type receiver, const uint8* pBuffer, uint32 length)
{
    volatile Lpuart_Uart_Ip_StatusType lpuartStatus = LPUART_UART_IP_STATUS_ERROR;
    volatile Flexio_Uart_Ip_StatusType flexioStatus = FLEXIO_UART_IP_STATUS_ERROR;
    uint32 remainingBytes;
    uint32 T_timeout = 0xFFFFFF;
    uint8 Rx_Buffer[MSG_LEN];

    memset(Rx_Buffer, 0 , MSG_LEN);

    if (receiver == FLEXIO_RECEIVER)
    {
        /* Uart_AsyncReceive transmit data */
        flexioStatus = Flexio_Uart_Ip_AsyncReceive(UART_FLEXIO_RX_CHANNEL, Rx_Buffer, length);
        if (FLEXIO_UART_IP_STATUS_SUCCESS != flexioStatus)
        {
            return FALSE;
        }
        /* Uart_AsyncSend transmit data */
        lpuartStatus = Lpuart_Uart_Ip_AsyncSend(UART_LPUART_INTERNAL_CHANNEL, pBuffer, length);
        if (LPUART_UART_IP_STATUS_SUCCESS != lpuartStatus)
        {
            return FALSE;
        }

        /* Check for no on-going transmission */
        do
        {
            lpuartStatus = Lpuart_Uart_Ip_GetTransmitStatus(UART_LPUART_INTERNAL_CHANNEL, &remainingBytes);
        } while (LPUART_UART_IP_STATUS_BUSY == lpuartStatus && 0 < T_timeout--);

        T_timeout = 0xFFFFFF;

        do
        {
            flexioStatus = Flexio_Uart_Ip_GetStatus(UART_FLEXIO_RX_CHANNEL, &remainingBytes);
        } while (FLEXIO_UART_IP_STATUS_BUSY == flexioStatus && 0 < T_timeout--);

        if ((FLEXIO_UART_IP_STATUS_SUCCESS != flexioStatus) || (LPUART_UART_IP_STATUS_SUCCESS != lpuartStatus))
        {
            return FALSE;
        }
    }
    else
    {
        /* Uart_AsyncReceive transmit data */
        lpuartStatus = Lpuart_Uart_Ip_AsyncReceive(UART_LPUART_INTERNAL_CHANNEL, Rx_Buffer, length);
        if (LPUART_UART_IP_STATUS_SUCCESS != lpuartStatus)
        {
            return FALSE;
        }
        /* Uart_AsyncSend transmit data */
        flexioStatus = Flexio_Uart_Ip_AsyncSend(UART_FLEXIO_TX_CHANNEL, pBuffer, length);
        if (FLEXIO_UART_IP_STATUS_SUCCESS != flexioStatus)
        {
            return FALSE;
        }

        /* Check for no on-going transmission */
        do
        {
            flexioStatus = Flexio_Uart_Ip_GetStatus(UART_FLEXIO_TX_CHANNEL, &remainingBytes);
        } while (FLEXIO_UART_IP_STATUS_BUSY == flexioStatus && 0 < T_timeout--);

        do
        {
            lpuartStatus = Lpuart_Uart_Ip_GetReceiveStatus(UART_LPUART_INTERNAL_CHANNEL, &remainingBytes);
        } while (LPUART_UART_IP_STATUS_BUSY == lpuartStatus && 0 < T_timeout--);

        if ((FLEXIO_UART_IP_STATUS_SUCCESS != flexioStatus) || (LPUART_UART_IP_STATUS_SUCCESS != lpuartStatus))
        {
            return FALSE;
        }
    }

    if(!User_Str_Cmp(pBuffer, (const uint8 *)Rx_Buffer, length))
    {
        return FALSE;
    }

    return TRUE;
}
/*!
  \brief The main function for the project.
  \details The startup initialization sequence is the following:
 * - startup asm routine
 * - main()
*/


/*
 * I2C read function wrapper for BMI270 driver.
 * NOTE: The 'intf_ptr' is the I2C slave address.
 */
BMI2_INTF_RETURN_TYPE bmi2_i2c_read(uint8_t reg_addr, uint8_t *reg_data, uint32_t len, void *intf_ptr)
{
    uint8_t dev_addr = *(uint8_t*)intf_ptr;
    Lpi2c_Ip_StatusType status;

    /* Set the slave address for the transaction */
    Lpi2c_Ip_MasterSetSlaveAddr(0, dev_addr, FALSE);

    /* Write the register address to read from */
    status = Lpi2c_Ip_MasterSendDataBlocking(0, &reg_addr, 1, FALSE, 1000);
    if (status != LPI2C_IP_SUCCESS_STATUS)
    {
        return BMI2_E_COM_FAIL;
    }

    /* Read the data from the register */
    status = Lpi2c_Ip_MasterReceiveDataBlocking(0, reg_data, len, TRUE, 1000);
    if (status != LPI2C_IP_SUCCESS_STATUS)
    {
        return BMI2_E_COM_FAIL;
    }

    return BMI2_OK;
}



BMI2_INTF_RETURN_TYPE bmi2_i2c_write(uint8_t reg_addr, const uint8_t *reg_data, uint32_t len, void *intf_ptr)
{
    uint8_t dev_addr = *(uint8_t*)intf_ptr;
    Lpi2c_Ip_StatusType status;
    uint8_t buffer[len + 1];

    /* Set the slave address for the transaction */
    Lpi2c_Ip_MasterSetSlaveAddr(0, dev_addr, FALSE);

    /* The first byte is the register address */
    buffer[0] = reg_addr;
    /* The rest of the buffer is the data to write */
    memcpy(&buffer[1], reg_data, len);

    /* Write the register address and data */
    status = Lpi2c_Ip_MasterSendDataBlocking(0, buffer, len + 1, TRUE, 1000);
    if (status != LPI2C_IP_SUCCESS_STATUS)
    {
        return BMI2_E_COM_FAIL;
    }

    return BMI2_OK;
}

/*
 * Delay function wrapper for BMI270 driver.
 * NOTE: This requires a delay function to be implemented.
 *       You can use a timer or a simple busy-wait loop.
 */
void bmi2_delay_us(uint32_t period, void *intf_ptr)
{
    /* Use an OsIf function or a custom busy-wait loop for the delay */
    /* For example, using OsIf_TimeDelayUs from another NXP component if available */
    /* OsIf_TimeDelayUs(period); */

    /* Or a simple, uncalibrated busy-wait loop: */
    volatile uint32_t i;
    for (i = 0; i < period * 10; i++);
}






int main(void)
{

	// BMI270 RELATED VARIABLES
	struct bmi2_dev bmi;
	int8_t rslt;
	uint8_t sensor_list[] = { BMI2_ACCEL, BMI2_GYRO }; /* Example: enable accel and gyro */
	struct bmi2_sens_data sensor_data;



	//UART BUFFER
	char uart_buffer[128];
	uint32 remainingBytes;




    /* Write your code here */
    volatile boolean isSendMsg1Success = FALSE;
    volatile boolean isSendMsg2Success = FALSE;

    /* Init clock  */
    Clock_Ip_Init(&Clock_Ip_aClockConfig[0]);

#if defined (FEATURE_CLOCK_IP_HAS_SPLL_CLK)
    while ( CLOCK_IP_PLL_LOCKED != Clock_Ip_GetPllStatus() )
    {
        /* Busy wait until the System PLL is locked */
    }

    Clock_Ip_DistributePll();
#endif
    /* Initialize all pins */
    Port_Ci_Port_Ip_Init(NUM_OF_CONFIGURED_PINS_PortContainer_0_BOARD_InitPeripherals, g_pin_mux_InitConfigArr_PortContainer_0_BOARD_InitPeripherals);

    /* Init Flexio common Mcl  */
    Flexio_Mcl_Ip_InitDevice(&Flexio_Ip_xFlexioInit);

    /* Initialize IRQs */
    IntCtrl_Ip_Init(&IntCtrlConfig_0);

    /* Initializes an UART driver*/
       Lpuart_Uart_Ip_Init(UART_LPUART_INTERNAL_CHANNEL, &Lpuart_Uart_Ip_xHwConfigPB_0);
       Flexio_Uart_Ip_Init(UART_FLEXIO_RX_CHANNEL, &Flexio_Uart_Ip_xHwConfigPB_0);
       Flexio_Uart_Ip_Init(UART_FLEXIO_TX_CHANNEL, &Flexio_Uart_Ip_xHwConfigPB_1);



    /* 3. Initialize LPI2C0 master */
    Lpi2c_Ip_MasterInit(0, &I2c_Lpi2cMasterChannel0);
    Lpi2c_Ip_MasterSetSlaveAddr(0, 0x68, FALSE);   // 7-bit address




    /* 2. Configure the BMI270 device structure */
       uint8_t bmi_dev_addr = BMI270_ADDR; // 0x68 or 0x69
       bmi.intf_ptr = &bmi_dev_addr;
       bmi.intf = BMI2_I2C_INTF;
       bmi.read = bmi2_i2c_read;
       bmi.write = bmi2_i2c_write;
       bmi.delay_us = bmi2_delay_us;
       bmi.read_write_len = 128; // Refer to BMI270 datasheet
       bmi.config_file_ptr = NULL; // Use NULL for now, can be used for advanced features

       /* 3. Initialize the BMI270 sensor */
          rslt = bmi270_init(&bmi);
          if (rslt != BMI2_OK)
          {
        	  // Send error message via UART
        	  sprintf(uart_buffer, "BMI270 Init Failed!\r\n");
        	  Lpuart_Uart_Ip_AsyncSend(UART_LPUART_INTERNAL_CHANNEL, (const uint8_t *)uart_buffer, strlen(uart_buffer));
        	//  while(1); // Stop on error
          }

          /* 4. Enable the desired sensors (e.g., accelerometer and gyroscope) */
          rslt = bmi2_sensor_enable(sensor_list, 2, &bmi);
          if (rslt != BMI2_OK)
          {
        	  // Send error message via UART
        	          sprintf(uart_buffer, "BMI270 Enable Sensor Failed!\r\n");
        	          Lpuart_Uart_Ip_AsyncSend(UART_LPUART_INTERNAL_CHANNEL, (const uint8_t *)uart_buffer, strlen(uart_buffer));
        //	          while(1); // Stop on error
          }






    // isSendMsg1Success = Send_Data(FLEXIO_RECEIVER, (const uint8 *)WELCOME_MSG_1, strlen(WELCOME_MSG_1));
    // isSendMsg2Success = Send_Data(LPUART_RECEIVER, (const uint8 *)WELCOME_MSG_2, strlen(WELCOME_MSG_2));
    while (1)
    {
    	 rslt = bmi2_get_sensor_data(&sensor_data, &bmi);
    	        if ((rslt == BMI2_OK) && (sensor_data.status & BMI2_DRDY_ACC) && (sensor_data.status & BMI2_DRDY_GYR))
    	        {
    	            /* Data is ready and can be used */
    	            /* For example, you can print accel X, Y, Z and gyro X, Y, Z values via UART */
    	             printf("ACCEL: X=%d, Y=%d, Z=%d\r\n", sensor_data.acc.x, sensor_data.acc.y, sensor_data.acc.z);
    	             printf("GYRO:  X=%d, Y=%d, Z=%d\r\n", sensor_data.gyr.x, sensor_data.gyr.y, sensor_data.gyr.z);
    	        }

    	        /* Delay before the next read */
    	        bmi.delay_us(50000, bmi.intf_ptr); // 50ms delay

        Lpuart_Uart_Ip_AsyncSend(UART_LPUART_INTERNAL_CHANNEL,(const uint8 *)WELCOME_MSG_1,
                                 strlen(WELCOME_MSG_1));

        //uint32 remainingBytes;
        while (Lpuart_Uart_Ip_GetTransmitStatus(UART_LPUART_INTERNAL_CHANNEL,&remainingBytes)
               == LPUART_UART_IP_STATUS_BUSY);

        Lpuart_Uart_Ip_AsyncSend(UART_LPUART_INTERNAL_CHANNEL,
                                 (const uint8 *)WELCOME_MSG_2,
                                 strlen(WELCOME_MSG_2));

        while (Lpuart_Uart_Ip_GetTransmitStatus(UART_LPUART_INTERNAL_CHANNEL,
                                                &remainingBytes)
               == LPUART_UART_IP_STATUS_BUSY);
    }




    Lpuart_Uart_Ip_Deinit(UART_LPUART_INTERNAL_CHANNEL);

    Flexio_Uart_Ip_Deinit(UART_FLEXIO_RX_CHANNEL);
    Flexio_Uart_Ip_Deinit(UART_FLEXIO_TX_CHANNEL);

    /* Deinit Flexio common Mcl  */
    Flexio_Mcl_Ip_DeinitDevice(UART_FLEXIO_RX_CHANNEL);
    Flexio_Mcl_Ip_DeinitDevice(UART_FLEXIO_RX_CHANNEL);

    Exit_Example((isSendMsg1Success == TRUE) && (isSendMsg2Success == TRUE));
    return 0; // This part is now unreachable
}

/** @} */
