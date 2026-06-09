/**
 * @file app_rtos.h
 * @brief FreeRTOS utility library for ESP32 (wrapper).
 *
 * This library provides a simplified, object-oriented interface for FreeRTOS features on ESP32,
 * including task creation, queues, timers, and event groups, making it easy to use with Arduino and ESP-IDF.
 */

#pragma once

#include <Arduino.h>
#include <functional>

#define RTOS_LIB_VERSION "1.5"

#define RTOS_LIB_WAIT_TICKS(ms) ((ms) == portMAX_DELAY ? portMAX_DELAY : pdMS_TO_TICKS(ms))

#ifndef RTOS_LIB_TLS_INDEX
#define RTOS_LIB_TLS_INDEX 1 // Note that index 0 is reserved for ESP-IDF internal uses.
#endif

#ifndef configNUM_THREAD_LOCAL_STORAGE_POINTERS
#error "configNUM_THREAD_LOCAL_STORAGE_POINTERS must be defined and greater than 0"
#endif

#if (configNUM_THREAD_LOCAL_STORAGE_POINTERS <= RTOS_LIB_TLS_INDEX)
#error "Increase configNUM_THREAD_LOCAL_STORAGE_POINTERS or adjust RTOS_LIB_TLS_INDEX"
#endif

#ifndef configTHREAD_LOCAL_STORAGE_DELETE_CALLBACKS
#error "FreeRTOS must provide vTaskSetThreadLocalStoragePointerAndDelCallback"
#endif

class RTOS
{
public:
    /**
     * @brief Task function type
     * This type is used to define the function that will be executed by the task.
     */
    using TaskFunction = std::function<void(void *)>;

    /**
     * @brief RTOS constructor
     * Initializes the RTOS library.
     * This constructor sets up the necessary components for FreeRTOS to function properly.
     */
    RTOS() = default;

    /*********************************
      TASK
    *********************************/
    /**
     * @brief Create a task
     * @param name Name of the task
     * @param stackSize Stack size for the task
     * @param function Function to run in the task
     * @param param Parameter to pass to the task function
     * @param priority Priority of the task
     * @param core Core to run the task on
     * @return Task handle if successful, NULL otherwise
     */
    TaskHandle_t taskCreate(const char *name, uint32_t stackSize, TaskFunction function, void *param = NULL, UBaseType_t priority = 5, BaseType_t core = tskNO_AFFINITY)
    {
        TaskInstance *instance = new TaskInstance{std::move(function), param};
        if (!instance)
            return NULL;

        TaskHandle_t handle;
        BaseType_t result = xTaskCreatePinnedToCore(
            _taskRun,
            name,
            stackSize,
            instance,
            priority,
            &handle,
            core);

        if (result == pdPASS)
        {
            // Register TLS pointer so if the task is deleted *before it ever runs*,
            // FreeRTOS will call our delete callback to free 'instance'.
            vTaskSetThreadLocalStoragePointerAndDelCallback(handle, RTOS_LIB_TLS_INDEX, instance, _tlsDeleteCallback);
            return handle;
        }

        // Task creation failed; free the instance.
        delete instance;
        return NULL;
    }

    /**
     * @brief Delete a task
     * @param taskHandle Handle of the task to delete or NULL to delete the current task.
     */
    void taskDelete(TaskHandle_t taskHandle = NULL)
    {
        vTaskDelete(taskHandle);
    }

    /**
     * @brief Suspend a task
     * @param taskHandle Handle of the task to suspend or NULL to suspend the current task.
     */
    void taskSuspend(TaskHandle_t taskHandle = NULL)
    {
        vTaskSuspend(taskHandle);
    }

    /**
     * @brief Resume a suspended task
     * @param taskHandle Handle of the task to resume or NULL to resume the current task.
     */
    void taskResume(TaskHandle_t taskHandle = NULL)
    {
        vTaskResume(taskHandle);
    }

    /**
     * @brief Delay a task for a specified time
     * @param ms Time in milliseconds to delay the task
     */
    void taskDelay(uint32_t ms)
    {
        vTaskDelay(pdMS_TO_TICKS(ms));
    }

    /**
     * @brief Delay-until pattern (periodic tasks). On first call, set *prevWake to xTaskGetTickCount().
     */
    void taskDelayUntil(TickType_t *prevWake, uint32_t periodMs)
    {
        vTaskDelayUntil(prevWake, pdMS_TO_TICKS(periodMs));
    }

    /**
     * @brief Yield the processor.
     */
    void taskYield()
    {
        taskYIELD();
    }

    /**
     * @brief Get current task handle.
     */
    TaskHandle_t taskGetCurrentHandle()
    {
        return xTaskGetCurrentTaskHandle();
    }

    /*********************************
      QUEUE
    *********************************/
    /**
     * @brief
     * Create a queue
     * @param queueLength Number of items (>=1).
     * @param itemSize Size of each item in the queue
     * @return Queue handle if successful, NULL otherwise
     */
    QueueHandle_t queueCreate(uint32_t queueLength, uint32_t itemSize)
    {
        return xQueueCreate(queueLength, itemSize);
    }

    /**
     * @brief Delete a queue (safe on NULL)
     * @param queueHandle Handle of the queue to delete
     */
    void queueDelete(QueueHandle_t queueHandle)
    {
        if (queueHandle)
            vQueueDelete(queueHandle);
    }

    /**
     * @brief Reset a queue to empty state.
     */
    BaseType_t queueReset(QueueHandle_t queueHandle)
    {
        return xQueueReset(queueHandle);
    }

    /**
     * @brief Send an item to a queue
     * @param queueHandle Handle of the queue to send to
     * @param itemToQueue Item to send to the queue
     * @param periodInMillisToWait Time in milliseconds to wait for space in the queue
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t queueSend(QueueHandle_t queueHandle, const void *itemToQueue, uint32_t periodInMillisToWait = 0)
    {
        return xQueueSend(queueHandle, itemToQueue, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Send an item to a queue from an ISR
     * @param queueHandle Handle of the queue to send to
     * @param itemToQueue Item to send to the queue
     * @param higherPriorityTaskWoken Pointer to a variable that will be set to pdTRUE if a higher priority task was woken
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t queueSendFromISR(QueueHandle_t queueHandle, const void *itemToQueue, BaseType_t *higherPriorityTaskWoken = NULL)
    {
        return xQueueSendFromISR(queueHandle, itemToQueue, higherPriorityTaskWoken);
    }

    /**
     * @brief Receive an item from a queue
     * @param queueHandle Handle of the queue to receive from
     * @param buffer Buffer to store the received item
     * @param periodInMillisToWait Time in milliseconds to wait for an item to be available
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t queueReceive(QueueHandle_t queueHandle, void *buffer, uint32_t periodInMillisToWait = 0)
    {
        return xQueueReceive(queueHandle, buffer, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Receive an item from a queue from an ISR
     * @param queueHandle Handle of the queue to receive from
     * @param buffer Buffer to store the received item
     * @param higherPriorityTaskWoken Pointer to a variable that will be set to pdTRUE if a higher priority task was woken
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t queueReceiveFromISR(QueueHandle_t queueHandle, void *buffer, BaseType_t *higherPriorityTaskWoken = NULL)
    {
        return xQueueReceiveFromISR(queueHandle, buffer, higherPriorityTaskWoken);
    }

    /**
     * @brief Overwrite an item in a queue (⚠️ only valid for queues of length 1)
     * @param queueHandle Handle of the queue to overwrite
     * @param itemToQueue Item to overwrite in the queue
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t queueOverwrite(QueueHandle_t queueHandle, const void *itemToQueue)
    {
        return xQueueOverwrite(queueHandle, itemToQueue);
    }

    /**
     * @brief Peek at the item at the front of a queue
     * @param queueHandle Handle of the queue to peek at
     * @param buffer Buffer to store the item
     * @param periodInMillisToWait Time in milliseconds to wait for an item to be available
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t queuePeek(QueueHandle_t queueHandle, void *buffer, uint32_t periodInMillisToWait = 0)
    {
        return xQueuePeek(queueHandle, buffer, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /*********************************
      TIMER
    *********************************/
    /**
     * @brief Create a timer
     * @param name Name of the timer
     * @param periodInMillis Period of the timer in milliseconds
     * @param callbackFunction Function to call when the timer expires
     * @param autoReload Whether the timer should auto-reload (true) or be one-shot (false)
     * @param timerID ID to assign to the timer (optional)
     * @return Handle to the created timer if successful, NULL otherwise
     */
    TimerHandle_t timerCreate(const char *name, uint32_t periodInMillis, TimerCallbackFunction_t callbackFunction, bool autoReload = true, void *timerID = NULL)
    {
        if (!name || !callbackFunction)
            return NULL;

        TickType_t periodTicks = periodInMillis == 0 ? portMAX_DELAY : RTOS_LIB_WAIT_TICKS(periodInMillis);
        return xTimerCreate(name, periodTicks, static_cast<BaseType_t>(autoReload), timerID, callbackFunction);
    }

    /**
     * @brief Start a timer
     * @param handle Handle of the timer to start
     * @param periodInMillisToWait Time in milliseconds to wait before starting the timer
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t timerStart(TimerHandle_t handle, uint32_t periodInMillisToWait = 0)
    {
        if (!handle)
            return pdFAIL;

        TickType_t periodTicks = xTimerGetPeriod(handle);
        if (periodTicks == portMAX_DELAY)
            return pdPASS;

        return xTimerStart(handle, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Stop a timer
     * @param handle Handle of the timer to stop
     * @param periodInMillisToWait Time in milliseconds to wait before stopping the timer
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t timerStop(TimerHandle_t handle, uint32_t periodInMillisToWait = 0)
    {
        if (!handle)
            return pdFAIL;

        return xTimerStop(handle, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Change the period of a timer
     * @param handle Handle of the timer to change
     * @param periodInMillis New period of the timer in milliseconds
     * @param periodInMillisToWait Time in milliseconds to wait before changing the period
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t timerChangePeriod(TimerHandle_t handle, uint32_t periodInMillis, uint32_t periodInMillisToWait = 0)
    {
        if (!handle)
            return pdFAIL;

        if (periodInMillis == 0)
        {
            BaseType_t s1 = xTimerStop(handle, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
            BaseType_t s2 = xTimerChangePeriod(handle, portMAX_DELAY, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
            return (s1 == pdPASS && s2 == pdPASS) ? pdPASS : pdFAIL;
        }

        return xTimerChangePeriod(handle, RTOS_LIB_WAIT_TICKS(periodInMillis), RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Restart a timer
     * @param handle Handle of the timer to restart
     * @param periodInMillisToWait Time in milliseconds to wait before restarting the timer
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t timerRestart(TimerHandle_t handle, uint32_t periodInMillisToWait = 0)
    {
        if (!handle)
            return pdFAIL;

        return xTimerReset(handle, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Delete a timer
     * @param handle Handle of the timer to delete
     * @param periodInMillisToWait Time in milliseconds to wait before deleting the timer
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t timerDelete(TimerHandle_t handle, uint32_t periodInMillisToWait = 0)
    {
        if (!handle)
            return pdFAIL;

        return xTimerDelete(handle, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /*********************************
     EVENT GROUP
    *********************************/
    /**
     * @brief Create an event group
     * @return Handle to the created event group
     */
    EventGroupHandle_t eventGroupCreate()
    {
        return xEventGroupCreate();
    }

    /**
     * @brief Set bits in an event group
     * @param eventGroupHandle Handle of the event group to set bits in
     * @param bitsToSet Bits to set in the event group
     * @return The current value of the event group
     */
    void eventGroupDelete(EventGroupHandle_t eventGroupHandle)
    {
        if (eventGroupHandle)
            vEventGroupDelete(eventGroupHandle);
    }

    /**
     * @brief Set bits in an event group
     * @param eventGroupHandle Handle of the event group to set bits in
     * @param bitsToSet Bits to set in the event group
     * @return The current value of the event group
     */
    EventBits_t eventGroupSetBits(EventGroupHandle_t eventGroupHandle, EventBits_t bitsToSet)
    {
        return xEventGroupSetBits(eventGroupHandle, bitsToSet);
    }

    /**
     * @brief Clear bits in an event group
     * @param eventGroupHandle Handle of the event group to clear bits in
     * @param bitsToClear Bits to clear in the event group
     * @return The current value of the event group
     */
    EventBits_t eventGroupClearBits(EventGroupHandle_t eventGroupHandle, EventBits_t bitsToClear)
    {
        return xEventGroupClearBits(eventGroupHandle, bitsToClear);
    }

    /**
     * @brief Wait for bits in an event group
     * @param eventGroupHandle Handle of the event group to wait for bits in
     * @param bitsToWaitFor Bits to wait for in the event group
     * @param periodInMillisToWait Time in milliseconds to wait for the bits
     * @param waitForAllBits If true, wait for all bits to be set, otherwise wait for any bit to be set
     * @param clearOnExit If true, clear the bits on exit
     * @return The current value of the event group
     */
    EventBits_t eventGroupWaitBits(EventGroupHandle_t eventGroupHandle, EventBits_t bitsToWaitFor, uint32_t periodInMillisToWait, bool waitForAllBits = true, bool clearOnExit = false)
    {
        return xEventGroupWaitBits(eventGroupHandle, bitsToWaitFor, (BaseType_t)clearOnExit, (BaseType_t)waitForAllBits, RTOS_LIB_WAIT_TICKS(periodInMillisToWait));
    }

    /**
     * @brief Get the current bits in an event group (non-blocking)
     * @param eventGroupHandle Handle of the event group to get bits from
     * @return The current value of the event group
     */
    EventBits_t eventGroupGetBits(EventGroupHandle_t eventGroupHandle)
    {
        return xEventGroupGetBits(eventGroupHandle);
    }

    /*********************************
      MUTEX
    *********************************/
    /**
     * @brief Create a mutex
     * @return Handle to the created mutex
     */
    SemaphoreHandle_t mutexCreate()
    {
        return xSemaphoreCreateMutex();
    }

    /**
     * @brief Delete a mutex (safe on NULL)
     * @param mutexHandle Handle of the mutex to delete
     */
    void mutexDelete(SemaphoreHandle_t m)
    {
        if (m)
            vSemaphoreDelete(m);
    }

    /**
     * @brief Lock a mutex
     * @param mutexHandle Handle of the mutex to lock
     * @param waitMs Time in milliseconds to wait for the mutex
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t mutexLock(SemaphoreHandle_t m, uint32_t waitMs = portMAX_DELAY)
    {
        return xSemaphoreTake(m, RTOS_LIB_WAIT_TICKS(waitMs));
    }

    /**
     * @brief Unlock a mutex
     * @param mutexHandle Handle of the mutex to unlock
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t mutexUnlock(SemaphoreHandle_t m)
    {
        return xSemaphoreGive(m);
    }

    /*********************************
      SEMAPHORE
    *********************************/
    /**
     * @brief Create a binary semaphore
     * @return Handle to the created binary semaphore
     */
    SemaphoreHandle_t binarySemaphoreCreate()
    {
        return xSemaphoreCreateBinary();
    }

    /**
     * @brief Delete a binary semaphore (safe on NULL)
     * @param semaphoreHandle Handle of the binary semaphore to delete
     */
    void semaphoreDelete(SemaphoreHandle_t s)
    {
        if (s)
            vSemaphoreDelete(s);
    }

    /**
     * @brief Take a binary semaphore
     * @param semaphoreHandle Handle of the binary semaphore to take
     * @param waitMs Time in milliseconds to wait for the semaphore
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t binarySemaphoreTake(SemaphoreHandle_t s, uint32_t waitMs = portMAX_DELAY)
    {
        return xSemaphoreTake(s, RTOS_LIB_WAIT_TICKS(waitMs));
    }

    /**
     * @brief Give a binary semaphore
     * @param semaphoreHandle Handle of the binary semaphore to give
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t binarySemaphoreGive(SemaphoreHandle_t s)
    {
        return xSemaphoreGive(s);
    }

    /**
     * @brief Give a binary semaphore from an ISR
     * @param semaphoreHandle Handle of the binary semaphore to give
     * @param hpw Pointer to a variable that will be set to pdTRUE if a higher priority task was woken
     * @return pdTRUE if successful, pdFALSE otherwise
     */
    BaseType_t binarySemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t *hpw = NULL)
    {
        return xSemaphoreGiveFromISR(s, hpw);
    }

    /*********************************
     MEMORY MANAGEMENT
    *********************************/
    /**
     * @brief Allocate memory from the FreeRTOS heap
     * @param size Size of the memory to allocate in bytes
     * @return Pointer to the allocated memory, or NULL if allocation failed
     */
    void *malloc(size_t size)
    {
        return pvPortMalloc(size);
    }

    /**
     * @brief Free memory allocated from the FreeRTOS heap
     * @param ptr Pointer to the memory to free
     */
    void free(void *ptr)
    {
        vPortFree(ptr);
    }

    /**
     * @brief Allocate memory from the FreeRTOS heap and initialize it to zero
     * @param num Number of elements to allocate
     * @param size Size of each element in bytes
     * @return Pointer to the allocated memory, or NULL if allocation failed
     */
    void *calloc(size_t num, size_t size)
    {
        return pvPortCalloc(num, size);
    }

    /*********************************
      MISC (ticks/time)
    *********************************/
    TickType_t getTickCount()
    {
        return xTaskGetTickCount();
    }

private:
    /**
     * @brief Task instance structure
     */
    struct TaskInstance
    {
        TaskFunction function;
        void *param;
    };

    /**
     * @brief TLS delete callback
     * @param index Index of the TLS pointer (not used)
     * @param p Pointer to the TLS data
     */
    static void _tlsDeleteCallback(int index, void *p)
    {
        (void)index;
        delete static_cast<TaskInstance *>(p);
    }

    /**
     * @brief Task function to run
     * @param param Parameter to pass to the task function
     */
    static void _taskRun(void *param)
    {
        // Cast the parameter to TaskInstance
        TaskInstance *instance = static_cast<TaskInstance *>(param);

        // Clear TLS immediately so if this task is deleted later, the kernel doesn't
        // try to free an instance we've already deleted here.
        vTaskSetThreadLocalStoragePointer(xTaskGetCurrentTaskHandle(), RTOS_LIB_TLS_INDEX, NULL);

        // Move the callable out, grab the arg, and free the instance now.
        TaskFunction fn = std::move(instance->function);
        void *arg = instance->param;
        delete instance;

        // Run the task function
        if (fn)
            fn(arg);

        // Self-terminate gracefully.
        vTaskDelete(NULL);
    }
};

inline RTOS rtos;