from django.urls import path

from . import views

urlpatterns = [
    path("", views.home, name="home"),
    path("rooms/<int:pk>/", views.room, name="room"),
    path("rooms/<int:pk>/history.json", views.room_history, name="room_history"),
    path("security/", views.security, name="security"),
    path("analytics/", views.analytics, name="analytics"),
    path("analytics/history.json", views.analytics_history, name="analytics_history"),
]
