#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");
	return 0;
}
