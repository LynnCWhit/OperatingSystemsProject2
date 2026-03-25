#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <stdint.h>

#define DECK_SIZE 52
#define MAX_PLAYERS 20

int player_count;
int m_cookies;

int cardDeck[DECK_SIZE];

int bagsOfCookies;
int cookieMaster;
int dealer;
int topCard;
int roundNumber;
int currentPlayer;   
int roundWinner;
int seed;

int hands[MAX_PLAYERS + 1];

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;

FILE *log_game;

// Initialize card deck
void initializeDeck(){
    for (int i = 0; i < DECK_SIZE; i++){
        cardDeck[i] = (i % 13) + 1;
    }
}

// Shuffle the card deck
void shuffleDeck(){
    for (int i = DECK_SIZE - 1; i > 0; i--){
        int j = rand() % (i + 1);
        int tmp = cardDeck[i];
        cardDeck[i] = cardDeck[j];
        cardDeck[j] = tmp;
    }
}

// Draw a card from the top of the pile
int drawCard(){
    if (topCard <= 0){
        return -1;
    }

    int drawnCard = cardDeck[topCard - 1];
    topCard--;
    return drawnCard;
}

// Discard a card to the bottom of the pile
void discardCard(int card){
    if (topCard >= DECK_SIZE){
        return;
    }

    for (int i = topCard - 1; i >= 0; i--){
        cardDeck[i + 1] = cardDeck[i];
    }
    
    cardDeck[0] = card;
    topCard++; 
}

// Eat randomly chosen 1 or 2 cookies
void eatCookies(int player_number){
    int eat = (rand() % 2) + 1;

    if (bagsOfCookies < eat){
        fprintf(log_game, "PLAYER %d: New bag of cookies has been opened.\n", player_number);
        bagsOfCookies = m_cookies;
    }

    bagsOfCookies -= eat;
    fprintf(log_game, "PLAYER %d: eats %d cookies\n", player_number, eat);
    fprintf(log_game, "BAG: %d cookies left\n", bagsOfCookies);
}

// Player actions
void *playerTurn(void *arg){
    int player_number = (int)(intptr_t)arg;

    for (int r = 1; r <= player_count; r++){
        pthread_mutex_lock(&lock);

        // Wait until it is okay to start the round
        while (roundNumber != r){
            pthread_cond_wait(&cond, &lock);
        }

        // When the round starts the dealer will distribute hand
        pthread_mutex_unlock(&lock);

        // Game actions for each round
        while (1){
            pthread_mutex_lock(&lock);

            // Players wait for their turn if there is no winner yet
            while (currentPlayer != player_number && roundWinner == -1){
                pthread_cond_wait(&cond, &lock);
            }

            // If there is a winner then exit the loop
            if (roundWinner != -1){
                pthread_mutex_unlock(&lock);
                break;
            }

            // Current player turn
            int hand = hands[player_number];
            int newCard = drawCard();

            // Prints out player cards
            fprintf(log_game, "PLAYER %d: hand %d\n", player_number, hand);
            fprintf(log_game, "PLAYER %d: draws %d\n", player_number, newCard);
            

            // Checks if cards match cookie master card and prints the winner
            if (hand == cookieMaster || newCard == cookieMaster){
                fprintf(log_game, "PLAYER %d: hand (%d,%d) <> Cookie Master card  is %d\n", player_number, hand, newCard, cookieMaster);
                fprintf(log_game, "PLAYER %d: wins round %d\n", player_number, r);
                roundWinner = player_number;

                // Prints out who lost the round
                for (int p = 1; p <= player_count; p++){
                    if (p != player_number){
                        fprintf(log_game, "PLAYER %d: lost round %d\n", p, r);
                    }
                }

                currentPlayer = -1;
                pthread_cond_broadcast(&cond);
                pthread_mutex_unlock(&lock);
                break;
            }

            // Discard one card at random if no match
            int discard = (rand() % 2 == 0) ? hand : newCard;
            fprintf(log_game, "PLAYER %d: discards %d\n", player_number, discard);
            discardCard(discard);

            // Update player's hand
            if (discard == hand){
                hands[player_number] = newCard;
            } 
            else{

                // Kept previous hand
                hands[player_number] = hand;
            }

            // Eat cookies
            eatCookies(player_number);

            // Next player is updated
            currentPlayer = (player_number % player_count) + 1;
            pthread_cond_broadcast(&cond);
            pthread_mutex_unlock(&lock);
        } // End round loop
    } // End rounds
    
    return NULL;
}

int main(int argc, char *argv[]){

    // Throws console print out if the proper number of arguments isn't present
    if (argc != 4){
        printf("Usage: %s <seed> <players> <cookies per bag>\n", argv[0]);
        return 1;
    }

    seed = atoi(argv[1]);
    player_count = atoi(argv[2]);
    m_cookies = atoi(argv[3]);

    // Checks if MAX_PLAYERS count is exceeded, picked 20 as max number of players
    if(player_count < 1 || player_count > MAX_PLAYERS){
        printf("players must be between 1 and %d\n", MAX_PLAYERS);
        return 1;
    }

    srand(seed);

    // Creates text file if not present and opens it to be logged in
    log_game = fopen("game_log_results.txt", "w");

    if (!log_game){
        perror("fopen");
        return 1;
    }

    // Player id's initialized
    pthread_t pid[MAX_PLAYERS + 1];

    // Initialize hands
    for (int i = 1; i <= player_count; ++i){ 
        hands[i] = -1;
    }

    // Initialize player threads
    for (int n = 1; n <= player_count; n++){
        if (pthread_create(&pid[n], NULL, playerTurn, (void *)(intptr_t)n)) {
            perror("pthread_create");
            return 1;
        }
    }

    // Run game: each player is dealer once
    for (int r = 1; r <= player_count; r++){
        pthread_mutex_lock(&lock);

        // Dealer sets up the round
        roundNumber = r;
        dealer = r;

        fprintf(log_game, "\n--- ROUND %d ---\n", r);

        // Initialize deck, shuffle deck, and deal cards
        initializeDeck();
        shuffleDeck();
        topCard = DECK_SIZE;

        cookieMaster = drawCard();
        fprintf(log_game, "DEALER %d: Cookie Master is %d\n", dealer, cookieMaster);

        // Deal one card to each player
        for (int p = 1; p <= player_count; p++){
            int c = drawCard();
            hands[p] = c;
            fprintf(log_game, "DEALER %d: deals %d to player %d\n", dealer, c, p);
        }

        bagsOfCookies = m_cookies;
        currentPlayer = (dealer % player_count) + 1;
        roundWinner = -1;

        // Wake all players for the new round
        pthread_cond_broadcast(&cond);
        pthread_mutex_unlock(&lock);

        // Wait for round to finish
        while (1){
            pthread_mutex_lock(&lock);

            if (roundWinner != -1){
                pthread_mutex_unlock(&lock);
                break;
            }

            pthread_mutex_unlock(&lock);
            usleep(1000);
        }

        fprintf(log_game, "PLAYER %d: Round ends\n", r);

        usleep(10000);
    }

    // Join threads
    for (int n = 1; n <= player_count; n++){
        pthread_join(pid[n], NULL);
    }

    fclose(log_game);
    return 0;
}

