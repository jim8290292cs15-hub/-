#include "store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Batch {
    int id;
    int quantity;
    int unit_cost;
    Batch *next;
};

struct Product {
    char id[16];
    char name[32];
    int price;
    int has_price;
    Batch *batches;
    Batch *batch_tail;
    Product *next;
};

struct CartItem {
    char product_id[16];
    int quantity;
    CartItem *next;
};

struct Cart {
    char id[16];
    CartItem *items;
    Cart *next;
};

static void *checked_malloc(size_t size)
{
    void *memory = malloc(size);
    if (memory == NULL) {
        exit(1);
    }
    return memory;
}

static Product *find_product(const Store *store, const char *id)
{
    Product *product;
    for (product = store->products; product != NULL; product = product->next) {
        int comparison = strcmp(product->id, id);
        if (comparison == 0) {
            return product;
        }
        if (comparison > 0) {
            break;
        }
    }
    return NULL;
}

static Product *insert_product(Store *store, const char *id, const char *name)
{
    Product **link = &store->products;
    Product *product;

    while (*link != NULL && strcmp((*link)->id, id) < 0) {
        link = &(*link)->next;
    }
    if (*link != NULL && strcmp((*link)->id, id) == 0) {
        return *link;
    }

    product = (Product *)calloc(1, sizeof *product);
    if (product == NULL) {
        exit(1);
    }
    strcpy(product->id, id);
    strcpy(product->name, name);
    product->price = -1;
    product->next = *link;
    *link = product;
    store->product_count++;
    return product;
}

static void append_batch(Product *product, int id, int quantity, int unit_cost)
{
    Batch *batch = (Batch *)checked_malloc(sizeof *batch);
    batch->id = id;
    batch->quantity = quantity;
    batch->unit_cost = unit_cost;
    batch->next = NULL;
    if (product->batch_tail == NULL) {
        product->batches = batch;
    } else {
        product->batch_tail->next = batch;
    }
    product->batch_tail = batch;
}

static Cart *find_cart(const Store *store, const char *id)
{
    Cart *cart;
    for (cart = store->carts; cart != NULL; cart = cart->next) {
        if (strcmp(cart->id, id) == 0) {
            return cart;
        }
    }
    return NULL;
}

static void free_cart_items(CartItem *item)
{
    while (item != NULL) {
        CartItem *next = item->next;
        free(item);
        item = next;
    }
}

static void remove_cart(Store *store, Cart *target)
{
    Cart **link = &store->carts;
    while (*link != NULL && *link != target) {
        link = &(*link)->next;
    }
    if (*link != NULL) {
        *link = target->next;
        free_cart_items(target->items);
        free(target);
        store->open_cart_count--;
    }
}

static int batch_count(const Product *product)
{
    const Batch *batch;
    int count = 0;
    for (batch = product->batches; batch != NULL; batch = batch->next) {
        if (batch->quantity > 0) {
            count++;
        }
    }
    return count;
}

static int total_stock(const Product *product)
{
    const Batch *batch;
    int total = 0;
    for (batch = product->batches; batch != NULL; batch = batch->next) {
        total += batch->quantity;
    }
    return total;
}

static int stock_value(const Product *product)
{
    const Batch *batch;
    int value = 0;
    for (batch = product->batches; batch != NULL; batch = batch->next) {
        value += batch->quantity * batch->unit_cost;
    }
    return value;
}

static int cart_quantity(const Cart *cart, const char *product_id)
{
    const CartItem *item;
    for (item = cart->items; item != NULL; item = item->next) {
        int comparison = strcmp(item->product_id, product_id);
        if (comparison == 0) {
            return item->quantity;
        }
        if (comparison > 0) {
            break;
        }
    }
    return 0;
}

static void add_cart_item(Cart *cart, const char *product_id, int quantity)
{
    CartItem **link = &cart->items;
    CartItem *item;
    while (*link != NULL && strcmp((*link)->product_id, product_id) < 0) {
        link = &(*link)->next;
    }
    if (*link != NULL && strcmp((*link)->product_id, product_id) == 0) {
        (*link)->quantity += quantity;
        return;
    }
    item = (CartItem *)checked_malloc(sizeof *item);
    strcpy(item->product_id, product_id);
    item->quantity = quantity;
    item->next = *link;
    *link = item;
}

static void print_query(const Product *product)
{
    const Batch *batch;
    int stock = total_stock(product);
    if (product->has_price) {
        printf("QUERY %s %s price=%d stock=%d\n", product->id, product->name,
               product->price, stock);
    } else {
        printf("QUERY %s %s price=none stock=%d\n", product->id, product->name,
               stock);
    }
    for (batch = product->batches; batch != NULL; batch = batch->next) {
        if (batch->quantity > 0) {
            printf("  #%d qty=%d cost=%d\n", batch->id, batch->quantity,
                   batch->unit_cost);
        }
    }
}

static void print_report(const Store *store)
{
    const Product *product;
    printf("REPORT\n");
    for (product = store->products; product != NULL; product = product->next) {
        int stock = total_stock(product);
        if (stock > 0) {
            printf("  %s stock=%d value=%d\n", product->id, stock,
                   stock_value(product));
        }
    }
    printf("REVENUE %d\n", store->revenue);
    printf("COGS %d\n", store->cogs);
    printf("GIFTCOST %d\n", store->gift_cost);
    printf("PROFIT %d\n", store->revenue - store->cogs - store->gift_cost);
}

static int import_stock(Store *store, const char *filename)
{
    FILE *file = fopen(filename, "r");
    char line[130];
    int imported = 0;
    if (file == NULL) {
        puts("ERR FILE_OPEN");
        return 0;
    }
    while (fgets(line, sizeof line, file) != NULL) {
        char *id_end = strstr(line, "###");
        char *name_end;
        char *quantity_end;
        char id[16];
        char name[32];
        size_t id_length;
        size_t name_length;
        int quantity;
        int unit_cost;
        Product *product;

        if (id_end == NULL) {
            continue;
        }
        *id_end = '\0';
        id_length = strlen(line);
        if (id_length >= sizeof id) {
            fclose(file);
            puts("ERR FILE_OPEN");
            return 0;
        }
        strcpy(id, line);

        name_end = strstr(id_end + 3, "@@@");
        if (name_end == NULL) {
            fclose(file);
            puts("ERR FILE_OPEN");
            return 0;
        }
        *name_end = '\0';
        name_length = strlen(id_end + 3);
        if (name_length >= sizeof name) {
            fclose(file);
            puts("ERR FILE_OPEN");
            return 0;
        }
        strcpy(name, id_end + 3);

        quantity_end = strstr(name_end + 3, "&&&");
        if (quantity_end == NULL) {
            fclose(file);
            puts("ERR FILE_OPEN");
            return 0;
        }
        *quantity_end = '\0';
        quantity = atoi(name_end + 3);
        unit_cost = atoi(quantity_end + 3);
        product = find_product(store, id);
        if (product == NULL) {
            product = insert_product(store, id, name);
        }
        append_batch(product, store->next_batch_id++, quantity, unit_cost);
        imported++;
    }
    fclose(file);
    printf("OK IMPORT %d\n", imported);
    return 1;
}

static int save_store(const Store *store, const char *filename)
{
    FILE *file = fopen(filename, "w");
    const Product *product;
    int products = 0;
    int batches = 0;
    if (file == NULL) {
        puts("ERR FILE_OPEN");
        return 0;
    }
    for (product = store->products; product != NULL; product = product->next) {
        products++;
        batches += batch_count(product);
    }

    fprintf(file, "NEXT_BATCH %d\n", store->next_batch_id);
    fprintf(file, "PRODUCTS %d\n", products);
    for (product = store->products; product != NULL; product = product->next) {
        fprintf(file, "%s %d\n%s\n", product->id,
                product->has_price ? product->price : -1, product->name);
    }
    fprintf(file, "PROMO %d\n", store->promo_active ? 1 : 0);
    if (store->promo_active) {
        fprintf(file, "%s %d %s %d\n", store->promo_a, store->promo_n,
                store->promo_b, store->promo_percent);
    }
    fprintf(file, "TOTALS %d %d %d\n", store->revenue, store->cogs,
            store->gift_cost);
    fprintf(file, "BATCHES %d\n", batches);
    for (product = store->products; product != NULL; product = product->next) {
        const Batch *batch;
        for (batch = product->batches; batch != NULL; batch = batch->next) {
            if (batch->quantity > 0) {
                fprintf(file, "%s %d %d %d\n", product->id, batch->id,
                        batch->quantity, batch->unit_cost);
            }
        }
    }
    if (fclose(file) != 0) {
        puts("ERR FILE_OPEN");
        return 0;
    }
    puts("OK SAVE");
    return 1;
}

static void clear_product_list(Store *store)
{
    Product *product = store->products;
    while (product != NULL) {
        Product *next_product = product->next;
        Batch *batch = product->batches;
        while (batch != NULL) {
            Batch *next_batch = batch->next;
            free(batch);
            batch = next_batch;
        }
        free(product);
        product = next_product;
    }
    store->products = NULL;
    store->product_count = 0;
}

static void clear_cart_list(Store *store)
{
    Cart *cart = store->carts;
    while (cart != NULL) {
        Cart *next_cart = cart->next;
        free_cart_items(cart->items);
        free(cart);
        cart = next_cart;
    }
    store->carts = NULL;
    store->open_cart_count = 0;
}

static void load_store(Store *store, const char *filename)
{
    FILE *file = fopen(filename, "r");
    Store loaded;
    char line[130];
    int count;
    int i;

    if (file == NULL) {
        puts("ERR FILE_OPEN");
        return;
    }

    store_init(&loaded);
    if (fgets(line, sizeof line, file) != NULL) {
        sscanf(line, "NEXT_BATCH %d", &loaded.next_batch_id);
    }
    if (fgets(line, sizeof line, file) != NULL) {
        sscanf(line, "PRODUCTS %d", &count);
        for (i = 0; i < count; i++) {
            char id[16];
            int price;
            char name[130];
            if (fgets(line, sizeof line, file) == NULL) {
                break;
            }
            sscanf(line, "%15s %d", id, &price);
            if (fgets(name, sizeof name, file) == NULL) {
                name[0] = '\0';
            }
            name[strcspn(name, "\r\n")] = '\0';
            {
                Product *product = insert_product(&loaded, id, name);
                product->price = price;
                product->has_price = price != -1;
            }
        }
    }
    if (fgets(line, sizeof line, file) != NULL) {
        sscanf(line, "PROMO %d", &loaded.promo_active);
        if (loaded.promo_active) {
            if (fgets(line, sizeof line, file) != NULL) {
                sscanf(line, "%15s %d %15s %d", loaded.promo_a,
                       &loaded.promo_n, loaded.promo_b,
                       &loaded.promo_percent);
            }
        }
    }
    if (fgets(line, sizeof line, file) != NULL) {
        sscanf(line, "TOTALS %d %d %d", &loaded.revenue, &loaded.cogs,
               &loaded.gift_cost);
    }
    if (fgets(line, sizeof line, file) != NULL) {
        sscanf(line, "BATCHES %d", &count);
        for (i = 0; i < count; i++) {
            char id[16];
            int batch_id;
            int quantity;
            int unit_cost;
            Product *product;
            if (fgets(line, sizeof line, file) == NULL) {
                break;
            }
            sscanf(line, "%15s %d %d %d", id, &batch_id, &quantity,
                   &unit_cost);
            product = find_product(&loaded, id);
            if (product != NULL && quantity > 0) {
                append_batch(product, batch_id, quantity, unit_cost);
            }
        }
    }
    fclose(file);

    clear_cart_list(store);
    clear_product_list(store);
    store->products = loaded.products;
    store->product_count = loaded.product_count;
    store->next_batch_id = loaded.next_batch_id;
    store->revenue = loaded.revenue;
    store->cogs = loaded.cogs;
    store->gift_cost = loaded.gift_cost;
    store->promo_active = loaded.promo_active;
    strcpy(store->promo_a, loaded.promo_a);
    strcpy(store->promo_b, loaded.promo_b);
    store->promo_n = loaded.promo_n;
    store->promo_percent = loaded.promo_percent;
    loaded.products = NULL;
    puts("OK LOAD");
}

static int take_from_stock(Product *product, int quantity)
{
    int cost = 0;
    while (quantity > 0 && product->batches != NULL) {
        Batch *batch = product->batches;
        int taken = quantity < batch->quantity ? quantity : batch->quantity;
        batch->quantity -= taken;
        quantity -= taken;
        cost += taken * batch->unit_cost;
        if (batch->quantity == 0) {
            product->batches = batch->next;
            if (product->batches == NULL) {
                product->batch_tail = NULL;
            }
            free(batch);
        }
    }
    return cost;
}

static Product *choose_gift(const Store *store)
{
    Product *product;
    Product *best = NULL;
    int best_margin = 0;
    for (product = store->products; product != NULL; product = product->next) {
        int margin;
        if (!product->has_price || product->batches == NULL) {
            continue;
        }
        margin = product->price - product->batches->unit_cost;
        if (best == NULL || margin < best_margin ||
            (margin == best_margin && strcmp(product->id, best->id) < 0)) {
            best = product;
            best_margin = margin;
        }
    }
    return best;
}

static int checkout(Store *store, Cart *cart)
{
    CartItem *item;
    Product *product;
    int total = 0;
    int cost = 0;
    int gift_cost = 0;
    int gifts_expected;
    int gifts_given = 0;
    int a_quantity = store->promo_active
                         ? cart_quantity(cart, store->promo_a)
                         : 0;

    for (item = cart->items; item != NULL; item = item->next) {
        product = find_product(store, item->product_id);
        if (product == NULL || !product->has_price) {
            remove_cart(store, cart);
            puts("ERR NO_PRICE");
            return 1;
        }
        if (total_stock(product) < item->quantity) {
            char failed_id[16];
            strcpy(failed_id, product->id);
            remove_cart(store, cart);
            printf("ERR INSUFFICIENT %s\n", failed_id);
            return 1;
        }
    }

    for (item = cart->items; item != NULL; item = item->next) {
        int percent = 100;
        int subtotal;
        product = find_product(store, item->product_id);
        if (store->promo_active && a_quantity >= store->promo_n &&
            strcmp(product->id, store->promo_b) == 0) {
            percent = store->promo_percent;
        }
        subtotal = (product->price * item->quantity * percent + 50) / 100;
        total += subtotal;
    }

    for (item = cart->items; item != NULL; item = item->next) {
        product = find_product(store, item->product_id);
        cost += take_from_stock(product, item->quantity);
    }

    printf("RECEIPT %s\n", cart->id);
    for (item = cart->items; item != NULL; item = item->next) {
        int percent = 100;
        int subtotal;
        product = find_product(store, item->product_id);
        if (store->promo_active && a_quantity >= store->promo_n &&
            strcmp(product->id, store->promo_b) == 0) {
            percent = store->promo_percent;
        }
        subtotal = (product->price * item->quantity * percent + 50) / 100;
        if (percent == 100) {
            printf("  %s x%d @%d = %d\n", product->id, item->quantity,
                   product->price, subtotal);
        } else {
            printf("  %s x%d @%d *%d%% = %d\n", product->id, item->quantity,
                   product->price, percent, subtotal);
        }
    }
    printf("TOTAL %d\n", total);
    printf("COST %d\n", cost);

    gifts_expected = total / 1000;
    while (gifts_given < gifts_expected) {
        Product *gift = choose_gift(store);
        int unit_cost;
        if (gift == NULL) {
            break;
        }
        unit_cost = gift->batches->unit_cost;
        gift_cost += take_from_stock(gift, 1);
        gifts_given++;
        printf("GIFT %s @%d\n", gift->id, unit_cost);
    }
    if (gifts_given == 0) {
        puts("GIFT none");
    } else if (gifts_given < gifts_expected) {
        printf("GIFT_SHORT %d\n", gifts_expected - gifts_given);
    }
    store->revenue += total;
    store->cogs += cost;
    store->gift_cost += gift_cost;
    printf("PROFIT %d\n", total - cost - gift_cost);
    remove_cart(store, cart);
    return 1;
}

void store_init(Store *store)
{
    memset(store, 0, sizeof *store);
    store->next_batch_id = 1;
}

void store_free(Store *store)
{
    clear_cart_list(store);
    clear_product_list(store);
}

int store_execute(Store *store, char *line)
{
    char *command = strtok(line, " \t\r\n");
    char *arg1;
    char *arg2;
    char *arg3;
    char *arg4;
    Product *product;
    Cart *cart;

    if (command == NULL) {
        return 1;
    }
    arg1 = strtok(NULL, " \t\r\n");

    if (strcmp(command, "IMPORT") == 0) {
        import_stock(store, arg1);
    } else if (strcmp(command, "PRICE") == 0) {
        arg2 = strtok(NULL, " \t\r\n");
        product = find_product(store, arg1);
        if (product == NULL) {
            puts("ERR NO_PRODUCT");
        } else {
            product->price = atoi(arg2);
            product->has_price = 1;
            printf("OK PRICE %s %d\n", product->id, product->price);
        }
    } else if (strcmp(command, "PROMO") == 0) {
        arg2 = strtok(NULL, " \t\r\n");
        arg3 = strtok(NULL, " \t\r\n");
        arg4 = strtok(NULL, " \t\r\n");
        store->promo_active = 1;
        strcpy(store->promo_a, arg1);
        store->promo_n = atoi(arg2);
        strcpy(store->promo_b, arg3);
        store->promo_percent = atoi(arg4);
        puts("OK PROMO");
    } else if (strcmp(command, "CART") == 0) {
        cart = (Cart *)calloc(1, sizeof *cart);
        if (cart == NULL) {
            exit(1);
        }
        strcpy(cart->id, arg1);
        cart->next = store->carts;
        store->carts = cart;
        store->open_cart_count++;
        printf("OK CART %s\n", cart->id);
    } else if (strcmp(command, "ADD") == 0) {
        arg2 = strtok(NULL, " \t\r\n");
        arg3 = strtok(NULL, " \t\r\n");
        cart = find_cart(store, arg1);
        if (cart == NULL) {
            puts("ERR NO_CART");
        } else if (find_product(store, arg2) == NULL) {
            puts("ERR NO_PRODUCT");
        } else {
            int quantity = atoi(arg3);
            add_cart_item(cart, arg2, quantity);
            printf("OK ADD %s %s %d\n", cart->id, arg2,
                   cart_quantity(cart, arg2));
        }
    } else if (strcmp(command, "CHECKOUT") == 0) {
        cart = find_cart(store, arg1);
        if (cart == NULL) {
            puts("ERR NO_CART");
        } else {
            checkout(store, cart);
        }
    } else if (strcmp(command, "QUERY") == 0) {
        product = find_product(store, arg1);
        if (product == NULL) {
            puts("ERR NO_PRODUCT");
        } else {
            print_query(product);
        }
    } else if (strcmp(command, "REPORT") == 0) {
        print_report(store);
    } else if (strcmp(command, "SAVE") == 0) {
        save_store(store, arg1);
    } else if (strcmp(command, "LOAD") == 0) {
        load_store(store, arg1);
    } else if (strcmp(command, "QUIT") == 0) {
        puts("BYE");
        return 0;
    }
    return 1;
}
