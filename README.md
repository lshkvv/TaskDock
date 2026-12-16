# TaskDock

Управляемый запуск консольных программ Windows и сравнение двух реализаций одной задачи.

Сборка из корня репозитория, в каталоге build:

```bat
cmake -S . -B build
cmake --build build --config Release
```

Дальше команды запускаются из каталога примера, а `taskdock` — это `build\Release\taskdock.exe` или `build\taskdock.exe`.

## Что показать

1. Верный ответ. Из `examples\pair-sum`:

```bat
taskdock once suite.json --input cases\ok.in
```

Ожидается `PASS`. Оба вывели 2.

2. Ошибка в решении:

```bat
taskdock once suite.json --input cases\fail.in
```

Ожидается `WRONG_ANSWER`, Expected 3, Actual 2.

3. Серия от внешнего генератора:

```bat
taskdock stress suite.json --count 30 --seed 42
```

Первые тесты проходят. Case 7 даёт то же расхождение 3 против 2, вход лежит в `failures\case-7`.

4. Зависший процесс. Из `examples\hang`, таймаут 500 мс:

```bat
taskdock run hang.exe --timeout 500
```

Ожидается `TIMEOUT`. После команды `hang.exe` в диспетчере задач нет.

5. Повтор сохранённого теста:

```bat
taskdock replay failures\case-7
```

Снова Expected 3 и Actual 2. Генератор при повторе не запускается.

6. Проверка без эталона. Из `examples\no-reference` после сборки `solution.exe` и `crash.exe`:

```bat
taskdock once suite-ok.json --input empty.in
taskdock once suite-crash.json --input empty.in
```

Первая команда печатает `PASS`: процесс завершился с кодом 0 и уложился во время. Вторая печатает `NONZERO_EXIT`. Эталон не запускается, в `suite.json` его нет, режим называется `survive`.

Зависание без эталона, из `examples\hang`:

```bat
taskdock once suite.json --input empty.in
```

Ожидается `TIMEOUT`.

В конце stress печатается, сколько тестов прошло до первого FAIL и путь к каталогу ошибки.

## Соответствие курсу

Программа и процесс здесь разделены: TaskDock создаёт процесс вокруг уже собранного exe. Канал — это средство обмена между процессами. Дескриптор — запись в таблице объектов ядра, и дочернему процессу передаются только три стандартных потока. Job Object объединяет процесс и тех, кого он успеет создать, в одну группу: по таймауту и по Ctrl+C завершается группа. Свой планировщик TaskDock не подменяет. Несколько одновременных проверок в эту версию не входят: это была бы очередь фиксированного размера, а планировщик остался бы у Windows.
