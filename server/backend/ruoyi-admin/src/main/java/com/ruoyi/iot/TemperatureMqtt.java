package com.ruoyi.iot;

import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;
import org.eclipse.paho.client.mqttv3.*;
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.stereotype.Component;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.ruoyi.media.service.TemperatureMonitor;
import com.ruoyi.media.service.TemperatureMonitor.Telemetry;
import jakarta.annotation.PostConstruct;
import jakarta.annotation.PreDestroy;

@Component
@ConditionalOnProperty(name = "media.iot.enabled", havingValue = "true")
public class TemperatureMqtt
{
    public static final String TOPIC = "iot/room01/temperature";
    private static final Logger log = LoggerFactory.getLogger(TemperatureMqtt.class);
    private final TemperatureMonitor monitor;
    private final ObjectMapper json;
    private final MqttClient sensor;
    private final MqttClient collector;
    private final String password;
    private final ScheduledExecutorService timer = Executors.newScheduledThreadPool(2);
    private volatile boolean subscribed;

    public TemperatureMqtt(TemperatureMonitor monitor, ObjectMapper json,
                           @Value("${media.iot.password}") String password) throws MqttException
    {
        this.monitor = monitor;
        this.json = json;
        this.password = password;
        sensor = client("sensor");
        collector = client("collector");
    }

    private static MqttClient client(String name) throws MqttException
    {
        MqttClient client = new MqttClient("tcp://127.0.0.1:18883", name, new MemoryPersistence());
        client.setTimeToWait(2500);
        return client;
    }

    private void connect(MqttClient client) throws MqttException
    {
        if (client.isConnected()) return;
        MqttConnectOptions options = new MqttConnectOptions();
        options.setMqttVersion(MqttConnectOptions.MQTT_VERSION_3_1_1);
        options.setUserName(client.getClientId());
        options.setPassword(password.toCharArray());
        options.setConnectionTimeout(2);
        options.setKeepAliveInterval(5);
        options.setCleanSession(true);
        client.connect(options);
    }

    @PostConstruct
    public void start()
    {
        timer.scheduleWithFixedDelay(this::tick, 0, 1, TimeUnit.SECONDS);
        timer.scheduleWithFixedDelay(() -> {
            try { monitor.expire(); }
            catch (RuntimeException e) { log.error("Temperature timeout cleanup failed", e); }
        }, 1, 1, TimeUnit.SECONDS);
    }

    private void tick()
    {
        try
        {
            if (!collector.isConnected()) subscribed = false;
            connect(collector);
            if (!subscribed)
            {
                collector.subscribe(TOPIC, 1, (topic, message) -> receive(message));
                subscribed = true;
            }
            connect(sensor);
            Telemetry reading = monitor.nextMessage();
            if (reading != null) sensor.publish(TOPIC, json.writeValueAsBytes(reading), 1, false);
        }
        catch (Exception e)
        {
            subscribed = false;
            log.debug("MQTT unavailable, retrying on the next tick: {}", e.getMessage());
        }
    }

    private void receive(MqttMessage message)
    {
        if (message.isRetained() || message.getPayload().length > 512) return;
        try
        {
            monitor.accept(json.readValue(message.getPayload(), Telemetry.class));
        }
        catch (java.io.IOException e) { log.warn("Invalid TEMP-001 payload"); }
        catch (RuntimeException e) { log.error("Temperature rule failed", e); }
    }

    public boolean connected()
    {
        return subscribed && collector.isConnected() && sensor.isConnected();
    }

    @PreDestroy
    public void stop()
    {
        timer.shutdownNow();
        for (MqttClient client : new MqttClient[]{sensor, collector})
        {
            try { client.disconnectForcibly(0, 500); client.close(true); }
            catch (MqttException e) { log.debug("MQTT client already closed"); }
        }
    }
}
