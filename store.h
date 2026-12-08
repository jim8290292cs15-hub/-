#ifndef STORE_H
#define STORE_H

typedef struct Batch Batch;
typedef struct Product Product;
typedef struct CartItem CartItem;
typedef struct Cart Cart;

typedef struct {
    Product *products;
    Cart *carts;
    int product_count;
    int open_cart_count;
    int next_batch_id;
    int revenue;
    int cogs;
    int gift_cost;
    int promo_active;
    char promo_a[16];
    char promo_b[16];
    int promo_n;
    int promo_percent;
} Store;

void store_init(Store *store);
int store_execute(Store *store, char *line);
void store_free(Store *store);

#endif
