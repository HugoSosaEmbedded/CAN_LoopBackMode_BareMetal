#include "main.h"
#include <stdio.h>


void System_Clock_Config(void);
void GPIO_USART3(void);
void USART3_Init(void);
void Swap_Buffer(void);
void GPIO_CAN1(void);
void CAN1_Init(void);
void CAN1_TX(void);
void CAN1_RX(void);

char buffer1[64];
char buffer2[64];

char* fill_buffer = buffer2;
char* tx_buffer = buffer1;

volatile uint32_t i = 0;

int main(void)
{
	System_Clock_Config();
	GPIO_CAN1();
	CAN1_Init();
	GPIO_USART3();
	USART3_Init();
	CAN1_TX();
	CAN1_RX();

	while(1)
	{
		if(USART3->ISR & (1<<6)) // Check if transmission is complete
		{
			Swap_Buffer();
			i = 0;               // reinicia índice para ISR
			USART3->CR1 |= (1<<7); // reactivar TXEIE para que la ISR continúe transmitiendo
		}
	}

	return 0;
}

void System_Clock_Config(void)
{
	RCC->CR |= (1<<18); // HSE oscillator bypassed RCC_CR_HSEBYP
	RCC->CR |= (1<<16); //HSE oscillator, ON RCC_CR_HSEON
	while(!(RCC->CR & (1<<17))); //Wait until HSE oscillator is stable, RCC_CR_HSERDY
	FLASH->ACR &= ~(0xF<<0);
	FLASH->ACR |= (1<<0); // One wait state HCLK 54 MHz, FLASH_ACR_LATENCY
	RCC->PLLCFGR = (4<<0)  | // M = 4, PLL = 8 MHz / 4 = 2, MHz RCC_PLLCFGR_PLLM
                   (54<<6) | // N = 54,  PLL = 2 MHz * 54, RCC_PLLCFGR_PLLN
                   (0<<16) | // P = 2, PLL = 108 MHz / 2 = 54 MHz, RCC_PLLCFGR_PLLP
				   (1<<22) | // HSE oscillator clock selected as PLL, RCC_PLLCFGR_PLLSRC
				   (2<<24);  // Q = 2, RCC_PLLCFGR_PLLQ
	RCC->CR |= (1<<24); // PLL ON, RCC_CR_PLLON
	while(!(RCC->CR & (1<<25))); // Wait until PLL is ready, RCC_CR_PLLRDY

	//RCC->CFGR |= (4<<10) | (0<<13);
	RCC->CFGR |= (2<<0); // PLL used as the system clock, RCC_CFGR_SW_PLL
	while((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);
}

void CAN1_Init(void)
{

	RCC->APB1ENR |= (1<<25); // CAN 1 clock enable, RCC_APB!ENR_CAN1EN

	CAN1->MCR |= (1<<0); //  CAN_MCR_INRQ
	CAN1->MCR &= ~(1<<1); // Ensuring Sleep_mode is off CAN_MCR_SLEEP
	while((CAN1->MSR & (1<<0)) == 0); // Wait to CAN get into in initialization mode CAN_MSR_INAK
	CAN1->MCR |= (1<<2); // Priority driven by the request order(chronologically) CAN_MCR_TXFP
	CAN1->MCR &= ~(1<<3); //Receive FIFO not locked on overrun CAN_MCR_RFLM
	CAN1->MCR &= ~(1<<4); // The CAN hardware automatically retransmits the message until it has been successfully CAN_MCR_NART
	CAN1->MCR &= ~(1<<5); // The sleep mode is left on software by clearing the SLEEP bit CAN_MCR_AWUM
	CAN1->MCR &= ~(1<<6); // CAN_MCR_ABOM
	CAN1->MCR &= ~(1<<7); // Time triggered communication mode disabled CAN_MCR_TTCM

	/*----------------------------------------------- Bit timing ------------------------------------------------------------------------*/

	CAN1->BTR = (6<<0) // BRP = 6, CAN1_BTR_BRP
	          | (10<<16) // TS1 = 10, CAN_BTR_TS1
	          | (7<<20) // TS2 = 7, CAN_BTR_TS2
	          | (1<<24) // SJW = 1, CAN_BTR_SJW
              | (1<<30); //Loop Back mode enabled, CAN_BTR_LBKM

	/*------------------------------------------------- Filtering -------------------------------------------------------------------------*/

	CAN1->FMR |= (1<<0); // Initialization mode for the filters, CAN1_FMR_FINIT
	CAN1->FM1R &= ~(1<<0); // Two 32-bit registers of filter bank 0 are in Identifier Mask Mode, CAN_FM!R_FBM0
	CAN1->FS1R |= (1<<0); // Single 32-bit scale configuration to bank 0, CAN_FS1R_FSC0
	CAN1->FFA1R &= ~(1<<0); // Filter assigned to FIFO 0, CAN_FFA1R_FFA0
	CAN1->FA1R |= (1<<0); // Filter 0 is active,  CAN_FA1R_FACT0
	CAN1->sFilterRegister[0].FR1 = 0x00000000; // ID Filter
	CAN1->sFilterRegister[0].FR2 = 0x00000000; // Mask
	CAN1->FMR &= ~(1<<0); // Active filters mode, CAN1_FMR_FINIT

	CAN1->MCR &= ~(1<<0); //  CAN_MCR_INRQ, Left initialization mode
	while((CAN1->MSR & (1<<0))); // Wait until hardware confirms it left initialization mode

}

void GPIO_CAN1(void)
{
	//PD0  RX  PD1  TX
	RCC->AHB1ENR |= (1<<3); // Enable clock port D, RCC_AHB1ENR_GPIOBEN
	GPIOD->MODER &= ~((3<<0) | (3<<2));
	GPIOD->MODER |= ((2<<0) | (2<<2)); // PD1 and PD0 as alternate function
	GPIOD->OSPEEDR &= ~((3<<0) | (3<<2));
	GPIOD->OSPEEDR |= ((2<<0) | (2<<2)); // PD0 and PD1 high speed
	GPIOD->AFR[0] &= ~((0xF<<0) | (0xF<<4));
	GPIOD->AFR[0] |= ((9<<0) | (9<<4)); // PD0 y PD1 AF9

}

void CAN1_TX(void)
{
	uint32_t CODE = (CAN1->TSR >> 24) & 0x3; //Check value of CODE to know what mailbox is empty
	char data[4] = {'H', 'O', 'L', 'A'};
	if(CODE == 0)
	{
		//Mailbox0 empty
		CAN1->sTxMailBox[0].TIR = (0x123 << 21); //Identifier, CAN1_STID
		CAN1->sTxMailBox[0].TIR &= ~((1<<1) | (1<<2)); //Data frame, CAN1_RTR and Standard identifier, CAN1_IDE
		CAN1->sTxMailBox[0].TDTR = 0x4; // Data length code 4 bytes
		CAN1->sTxMailBox[0].TDLR = (data[3] << 24) | (data[2] << 16) | (data[1] << 8) | data[0];
		CAN1->sTxMailBox[0].TIR |= (1<<0); // Transmit mailbox request
		while(!(CAN1->TSR & (1<<0))); // Mailbox0 transmission complete

	}

	else if(CODE == 1)
	{
		//Mailbox1 empty
	}

	else if(CODE ==2)
	{
		//Mailbox2 empty
	}

	else
	{
		//All busies
	}
}

void CAN1_RX(void)
{
	char msg[5];
	//uint32_t timeout = 100000;
	while(!(CAN1->RF0R & 0x3));
	uint32_t received = CAN1->sFIFOMailBox[0].RDLR;
	msg[0] = received & 0xFF;
	msg[1] = (received >> 8) & 0xFF;
	msg[2] = (received >> 16) & 0xFF;
	msg[3] = (received >> 24) & 0xFF;
	msg[4] = '\0';

	sprintf(fill_buffer, "Message received: %s\r\n", msg);
	CAN1->RF0R |= (1<<5);
}

void USART3_Init(void)
{
	RCC->APB1ENR |= (1<<18); //Enable clock for USART3

	USART3->CR1 &= ~(1<<15); // Oversamplig  by 16, USART3_CR1_OVER8
	USART3->CR1 &= ~(1<<12); // 8 data bits as word length, USART3_CR1_M0
	USART3->CR1 &= ~(1<<28); // 1 Start bit, 8 data bits, n stop bits, USART3_CR1_M1
	USART3->CR1 |= (1<<3); //Transmitter is enabled, USART3_CR1_TE

	USART3->CR2 &= ~((1<<12) | (1<<13)); // USART configured with 1 stop bit, USART3_CR2_STOP
	USART3->BRR = (29<<4) | 5; // Baud rate desired 115200

	USART3->CR1 |= (1<<0); //USART enable, USART3_CR1_UE

	NVIC_EnableIRQ(USART3_IRQn);
	NVIC_SetPriority(USART3_IRQn,1);
	USART3->CR1 |= (1<<7); //Enable TXEIE interrupt, USART3_CR1_TXEIE
}

void GPIO_USART3(void)
{
	//PD8 TX, PD9 RX
	RCC->AHB1ENR |= (1<<3); // Enable clock port D, RCC_AHB1ENR_GPIODEN
	GPIOD->MODER &= ~((3<<16) | (3<<18));
	GPIOD->MODER |= ((2<<16) | (2<<18)); // PD8 and PD9 as alternate function
	GPIOD->OSPEEDR &= ~((3<<16) | (3<<18));
	GPIOD->OSPEEDR |= ((2<<16) | (2<<18)); // PD8 and PD9 high speed
	GPIOD->AFR[1] &= ~((0xF<<0) | (0xF<<4));
	GPIOD->AFR[1] |= ((7<<0) | (7<<4)); // PD8 y PD9 AF7
}

void USART3_IRQHandler(void)
{
	if(USART3->ISR & (1<<7)) // USART3_ISR_TXE Check if data has been transferred to the shift register
	{
		if(tx_buffer[i] != '\0')
		{
			USART3->TDR = tx_buffer[i++]; //Read data into transmit data register
		}

		else
		{
			USART3->CR1 &= ~(1<<7); //Disable TXEIE interrupt, USART3_CR1_TXEIE
		}
	}
}

void Swap_Buffer(void)
{
	char* tmp = tx_buffer;
	tx_buffer = fill_buffer;
	fill_buffer = tmp;
}


