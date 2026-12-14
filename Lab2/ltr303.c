#include "ltr303.h"



int file;

static __s32 read_byte(int file, __u8 command){
    __s32 res;
    res = i2c_smbus_read_byte_data(file, command);
    if (res < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        exit(1);
    }
    return res;
}

static __s32 write_byte(int file, __u8 command, __u8 value){
    __s32 res;
    res = i2c_smbus_write_byte_data(file, command, value);
    if (res < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        exit(1);
    }
    return res;
}


int32_t init(int adapter_nr){
    
    char filename[20];
    //int adapter_nr = 1; /* probably dynamically determined */
    sprintf(filename,"/dev/i2c-%d",adapter_nr);
    printf("filename: %s\n",filename);
    if ((file = open(filename,O_RDWR)) < 0) {
        /* ERROR HANDLING; you can check errno to see what went wrong */
        printf("Error opening file\n");
        exit(1);
    }
    
    int addr = 0x29; /* The I2C address */
    if (ioctl(file,I2C_SLAVE,addr) < 0) {
        /* ERROR HANDLING; you can check errno to see what went wrong */
        printf("Error setting I2C slave address\n");
        exit(1);
    }
    
};

int32_t set_active(void){    
    //write_byte(file,0x80,0x01);
    if (write_byte(file,0x80,0x01) < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        printf("Error setting active\n");
        exit(1);
    }
    return 1;
};

int32_t has_new_data(void){
    __s32 res;
    res = read_byte(file,0x8C);
    if(res < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        printf("Error checking new data\n");
        exit(1);
    }
    else{
        res = (res & 0x04)>>2;
        return (uint32_t)res;
        //return 1;
    }
    
};

uint16_t sample_data_ch1(void){
    __s32 res;
    res = read_byte(file,0x88);
    //__s32 res2 = read_byte(file,0x89);
    if(res < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        printf("Error sampling data ch1\n");
        exit(1);
    }
    __s32 res2 = read_byte(file,0x89);
    if(res2 < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        printf("Error sampling data ch1\n");
        exit(1);
    }
    //combine the two bytes into a single 16-bit value
    res = (res2 << 8) | res;
    return (uint16_t)res;
};

uint16_t sample_data_ch0(void){
    __s32 res;
    res = read_byte(file,0x8A);
    //__s32 res2 = read_byte(file,0x8B);
    if(res < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        printf("Error sampling data ch0\n");
        exit(1);
    }
    __s32 res2 = read_byte(file,0x8B);
    if(res2 < 0) {
        /* ERROR HANDLING: i2c transaction failed */
        printf("Error sampling data ch0\n");
        exit(1);
    }
    //combine the two bytes into a single 16-bit value
    res = (res2 << 8) | res;
    return (uint16_t)res;
};

int32_t data_valid(void){
    __s32 res;
    res = read_byte(file, 0x8A);
    if (res < 0) {
        printf("Error checking data validity\n");
        return -1;
    }
    res = (res & 0x80)>>7;
    return (uint32_t)res;

    //return 1;
}

float als_int_read(void) {
    //Måste läsa de tre första bitarna från read_byte(file, 0x85), bitbanga; //
    __s32 res = read_byte(file,0x85);
    res = (res>>3) &0x07;
    //printf("ALS_INT: %d\n", res); //for debbuging
    
    switch(res) { //Från datablad
        case 0x00:
            return 100.0f;
        case 0x01:
            return 50.0f;
        case 0x02:
            return 200.0f;
        case 0x03:
            return 400.0f;
        case 0x04:
            return 150.0f;
        case 0x05:
            return 250.0f;
        case 0x06:
            return 300.0f;
        case 0x07:
            return 350.0f;
        default:
            return (float)res;
    }         
}

int32_t set_als_gain(int gain) {
    __s32 res;
    switch(gain) {
        case 1:
            res = 0x00;
            break;
        case 2:
            res = 0x01;
            break;
        case 4:
            res = 0x02;
            break;
        case 8:
            res = 0x03;
            break;
        case 48:
            res = 0x06;
            break;
        case 96:
            res = 0x07;
            break;
        default:
            printf("Invalid ALS gain\n");
            //exit(1);
            return -1;
    }
    res = (res<<2);
    
    __s32 res2 = read_byte(file,0x80);

    //combine res & res2

    //res = (res & 0x03) | (res2 & 0xFC);
    res2 = res2 & 0xE3; // Nollställer gamla värden
    //res2 = res2 & 0x03;
    //__s32 res2 = 0xE3;
    res = res | res2;

    if(write_byte(file,0x80,res) < 0) {
        printf("Error setting ALS gain\n");
        //exit(1);
        return -1;
    }
    return 1;
}

int als_gain_read(void) {
    __s32 res = read_byte(file,0x80);
    res = (res>>2) &0x07;
//    printf("ALS_GAIN: %d\n", res); //for debbuging
    
    switch(res) { //Från datablad
        case 0x00:
            //printf("ALS_GAIN: 1\n");
            return 1;
        case 0x01:
            //printf("ALS_GAIN: 2\n");
            return 2;
        case 0x02:
            //printf("ALS_GAIN: 4\n");
            return 4;
        case 0x03:
            //printf("ALS_GAIN: 8\n");
            return 8;
        case 0x04:
            return res; //error
        case 0x05:
            return res; //error
        case 0x06:
            //printf("ALS_GAIN: 48\n");
            return 48;
        case 0x07:
            //printf("ALS_GAIN: 96\n");
            return 96;
        default:
            return -1; //error
    }
}

float luxConv(uint16_t ch0, uint16_t ch1) {
    // Implementation for lux conversion
//RATIO = CH1/(CH0+CH1)
//IF (RATIO < 0.45)
//ALS_LUX = (1.7743 * CH0 + 1.1059 * CH1) / ALS_GAIN / ALS_INT
//ELSEIF (RATIO < 0.64 && RATIO >= 0.45)
//ALS_LUX = (4.2785 * CH0 – 1.9548 * CH1) / ALS_GAIN / ALS_INT
//ELSEIF (RATIO < 0.85 && RATIO >= 0.64)
//ALS_LUX = (0.5926 * CH0 + 0.1185 * CH1) / ALS_GAIN / ALS_INT
//ELSE
//ALS_LUX = 0
//END
    float als_lux;
    float als_int = als_int_read()/100.0f;
    int als_gain = als_gain_read();

    //printf("ALS_INT: %2.2f, ALS_GAIN: %d\n", als_int, als_gain); //for debugging
    
    float ratio = (float)ch1 / (ch0 + ch1);
    if (ratio < 0.45) {
        // Implementation for the first condition
        als_lux = (1.7743f * ch0 + 1.1059f * ch1)/als_gain/als_int;
    }
    else if (ratio < 0.64 && ratio >= 0.45) {
        // Implementation for the second condition
        als_lux = (4.2785f * ch0 - 1.9548f * ch1)/als_gain/als_int;
    }
    else if (ratio < 0.85 && ratio >= 0.64) {
        // Implementation for the third condition
        als_lux = (0.5926f * ch0 + 0.1185f * ch1)/als_gain/als_int;
    }
    else {
        // Implementation for the else condition
        als_lux = 0;
    }

    return als_lux;
}