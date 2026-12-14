/*test.c - testprogram (har funktionen main) som initierar sensorn, kontinuerligt samplar data och skriver ut datat i terminalen.

    Glöm inte att länka mot biblioteket med -li2c
*/

#include "ltr303.h"



int increase(int x){

    switch (x)
    {
    case 1:
        /* code */
        x = 2;
        break;
    case 2:
        x = 4;
        break;
    case 4:
        x = 8;
        break;
    case 8: 
        x = 48;
        break;
    case 48:
        x = 96;
        break;
    default:
        break;
    }
    return x;
}

int decrease(int x){
    switch (x)
    {
    case 96:
        x = 48;
        break;
    case 48:
        x = 8;
        break;
    case 8:
        x = 4;
        break;
    case 4:
        x = 2;
        break;
    case 2:
        x = 1;
        break;
    default:
        break;
    }
    return x;
}

int main(){
    
    int adapter_nr = 1; /* probably dynamically determined */
    printf("Initializing sensor...\n");
    init(adapter_nr);

    if(set_active() < 0) {
        printf("Error setting active\n");
        exit(1);
    }
    else{
        printf("Sensor set to active\n");
    }
    //set_als_gain(1); // Set ALS gain to 1

    int var = 1;
    
    while(1){
        if(has_new_data()){
            uint16_t ch0 = sample_data_ch0();
            uint16_t ch1 = sample_data_ch1();
            printf("\nch0: %d / gain: %d, ch1: %d\n",ch0,als_gain_read(),ch1);
            
            if(ch0<1000 && var != 96){
                printf("Increasing ALS gain\n");
                var = increase(var);
                set_als_gain(var);

                usleep(1000000); //sleep for 1 second
            }
            else if(ch0>3000 && var != 1 && data_valid() == 1){
                printf("Decreasing ALS gain\n");
                var = decrease(var);
                set_als_gain(var);

                usleep(1000000); //sleep for 1 second
            }
            //float lux = luxConv(ch0, ch1);
            //printf("Lux: %.2f\n", lux);
        }
        else{
            printf("No new data\n");
        }
        usleep(1000000); //sleep for 1 second
    }
    
    return 0;
}